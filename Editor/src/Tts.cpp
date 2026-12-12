#include "Tts.h"

#include "Theme.h"

#include <QAudioOutput>
#include <QComboBox>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QMediaPlayer>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#ifndef CREATE_NO_WINDOW
#define CREATE_NO_WINDOW 0x08000000
#endif

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#endif

namespace {
QString settingsPath();
QByteArray normalizeWav(const QByteArray &in);

QString breezeServerPath(const QString &root)
{
    if (root.isEmpty())
        return QString();
    return QDir(root).filePath(QStringLiteral("app/breeze-server.exe"));
}

QString breezeModelPath(const QString &root)
{
    if (root.isEmpty())
        return QString();
    // 优先用标准文件名，其次目录下任意 .gguf
    const QString standard = QDir(root).filePath(QStringLiteral("breeze-tts-2-f16.gguf"));
    if (QFileInfo::exists(standard))
        return standard;
    const QStringList models = QDir(root).entryList({QStringLiteral("*.gguf")}, QDir::Files);
    return models.isEmpty() ? QString() : QDir(root).filePath(models.first());
}

// 依次尝试：设置里记住的目录 → 环境变量 BREEZE_TTS_HOME → 程序目录旁边 → 常见盘符根目录
QString detectBreezeRoot()
{
    QSettings settings(settingsPath(), QSettings::IniFormat);
    QStringList candidates;
    const QString saved = settings.value(QStringLiteral("tts/breezeDir")).toString();
    if (!saved.isEmpty())
        candidates << saved;
    const QByteArray env = qgetenv("BREEZE_TTS_HOME");
    if (!env.isEmpty())
        candidates << QString::fromLocal8Bit(env);
    const QString appDir = QCoreApplication::applicationDirPath();
    candidates << QDir(appDir).filePath(QStringLiteral("../Breeze-TTS-2"))
               << QDir(appDir).filePath(QStringLiteral("Breeze-TTS-2"));
    for (const QString &drive : {QStringLiteral("F:"), QStringLiteral("D:"), QStringLiteral("E:"),
                                 QStringLiteral("C:")})
        candidates << drive + QStringLiteral("/Breeze-TTS-2");

    for (const QString &candidate : candidates) {
        const QString root = QDir::cleanPath(candidate);
        if (QFileInfo::exists(breezeServerPath(root)))
            return root;
    }
    return QString();
}
} // namespace

QString TtsService::breezeRoot()
{
    return detectBreezeRoot();
}

void TtsService::setBreezeRoot(const QString &dir)
{
    QSettings settings(settingsPath(), QSettings::IniFormat);
    settings.setValue(QStringLiteral("tts/breezeDir"), QDir::cleanPath(dir));
}

bool TtsService::breezeAvailable()
{
    const QString root = detectBreezeRoot();
    return !root.isEmpty() && !breezeModelPath(root).isEmpty();
}

namespace {
QString settingsPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("settings.ini"));
}

// Breeze 返回的是流式 WAV：RIFF 头与 data 块的长度都写成 0xFFFFFFFF。
// 严格按长度解析的播放器（winmm、部分解码器、导出后的 VLC）会判定文件无效而不出声，
// 这里按实际字节数修正两个长度字段。
QByteArray normalizeWav(const QByteArray &in)
{
    if (in.size() < 44 || !in.startsWith("RIFF") || in.mid(8, 4) != "WAVE")
        return in;
    QByteArray out = in;
    auto put32 = [&out](int at, qint64 value) {
        const quint32 v = quint32(qBound<qint64>(0, value, 0xFFFFFFFFLL));
        out[at] = char(v & 0xFF);
        out[at + 1] = char((v >> 8) & 0xFF);
        out[at + 2] = char((v >> 16) & 0xFF);
        out[at + 3] = char((v >> 24) & 0xFF);
    };
    put32(4, out.size() - 8);

    int pos = 12;
    while (pos + 8 <= out.size()) {
        const QByteArray id = out.mid(pos, 4);
        const quint32 len = quint32(uchar(out[pos + 4])) | (quint32(uchar(out[pos + 5])) << 8)
                            | (quint32(uchar(out[pos + 6])) << 16)
                            | (quint32(uchar(out[pos + 7])) << 24);
        if (id == "data") {
            put32(pos + 4, out.size() - pos - 8);
            break;
        }
        if (len == 0 || pos + 8 + qint64(len) > out.size())
            break;
        pos += 8 + int(len) + int(len & 1u);
    }
    return out;
}
} // namespace

TtsService::TtsService(QObject *parent) : QObject(parent)
{
    m_net = new QNetworkAccessManager(this);
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(1000);
    connect(m_pollTimer, &QTimer::timeout, this, &TtsService::pollHealth);
}

bool TtsService::probePort(int port)
{
    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, quint16(port));
    if (!socket.waitForConnected(120))
        return false;
    socket.write("GET /health HTTP/1.0\r\nHost: 127.0.0.1\r\n\r\n");
    socket.waitForBytesWritten(150);
    if (!socket.waitForReadyRead(500)) {
        socket.close();
        return false;
    }
    const QByteArray resp = socket.readAll();
    socket.close();
    return resp.contains("\"status\":\"ok\"");
}

bool TtsService::detect()
{
    const int candidates[] = {m_port, 8085, 8090, 8095, 8100, 8105};
    for (int p : candidates) {
        if (p <= 0)
            continue;
        if (probePort(p)) {
            if (m_port != p) {
                m_port = p;
                emit readyChanged(true, p);
            }
            return true;
        }
    }
    if (m_port != 0) {
        m_port = 0;
        emit readyChanged(false, 0);
    }
    return false;
}

void TtsService::startServer()
{
    if (detect()) {
        emit status(QStringLiteral("Breeze TTS 已在端口 %1 运行").arg(m_port));
        return;
    }
    const QString root = detectBreezeRoot();
    const QString exe = breezeServerPath(root);
    const QString model = breezeModelPath(root);
    if (root.isEmpty() || !QFileInfo::exists(exe) || model.isEmpty()) {
        emit failed(QStringLiteral("未找到 Breeze 语音模型：请在「语音合成」里选择 Breeze 安装目录，"
                                   "或把引擎切换为「Windows 系统语音」"));
        return;
    }
    if (m_server && m_server->state() != QProcess::NotRunning) {
        emit status(QStringLiteral("服务正在启动，请稍候…"));
        return;
    }

    QTcpServer probe;
    int port = 8085;
    bool found = false;
    for (int p = 8085; p <= 8105; p += 5) {
        if (probe.listen(QHostAddress::LocalHost, quint16(p))) {
            port = p;
            found = true;
            probe.close();
            break;
        }
    }
    if (!found) {
        emit failed(QStringLiteral("8085-8105 没有空闲端口"));
        return;
    }

    m_server = new QProcess(this);
    m_server->setProgram(exe);
    m_server->setArguments({model, QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
                           QStringLiteral("--port"), QString::number(port),
                           QStringLiteral("--te-cpu")});
    m_server->setWorkingDirectory(QDir(root).filePath(QStringLiteral("app")));
    m_server->setCreateProcessArgumentsModifier(
        [](QProcess::CreateProcessArguments *args) { args->flags |= CREATE_NO_WINDOW; });
    connect(m_server, &QProcess::readyReadStandardOutput, this, [this] {
        const QByteArray out = m_server->readAllStandardOutput();
        if (!out.isEmpty())
            emit status(QString::fromLocal8Bit(out).trimmed().right(200));
    });
    m_server->start();
    if (!m_server->waitForStarted(3000)) {
        emit failed(QStringLiteral("无法启动 Breeze TTS 服务"));
        return;
    }
    m_port = port;
    m_pollTries = 0;
    emit status(QStringLiteral("正在加载模型（约 30-40 秒，首次较慢）…"));
    m_pollTimer->start();
}

void TtsService::pollHealth()
{
    if (m_port <= 0) {
        m_pollTimer->stop();
        return;
    }
    ++m_pollTries;
    if (m_pollTries > 240) {
        m_pollTimer->stop();
        emit failed(QStringLiteral("Breeze TTS 启动超时"));
        return;
    }
    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/health").arg(m_port)));
    req.setTransferTimeout(900);
    QNetworkReply *reply = m_net->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray body = reply->readAll();
        const bool ok = reply->error() == QNetworkReply::NoError && body.contains("\"status\":\"ok\"");
        reply->deleteLater();
        if (ok) {
            m_pollTimer->stop();
            emit status(QStringLiteral("Breeze TTS 已就绪（端口 %1）").arg(m_port));
            emit readyChanged(true, m_port);
        }
    });
}

void TtsService::synthesize(const QString &text, const QString &instruction, double cfgScale,
                            int seed)
{
    if (!ready()) {
        emit failed(QStringLiteral("语音服务未就绪"));
        return;
    }
    if (text.trimmed().isEmpty()) {
        emit failed(QStringLiteral("文本为空"));
        return;
    }
    QJsonObject body;
    body["model"] = "tts-1";
    body["input"] = text;
    body["instructions"] = instruction;
    body["response_format"] = "wav";
    body["stream_format"] = "audio";
    body["cfg_scale"] = cfgScale;
    body["seed"] = seed;

    QNetworkRequest req(QUrl(QStringLiteral("http://127.0.0.1:%1/v1/audio/speech").arg(m_port)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setTransferTimeout(600000);
    emit status(QStringLiteral("正在合成语音…"));
    QNetworkReply *reply = m_net->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        const QByteArray data = reply->readAll();
        const int httpStatus = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const auto err = reply->error();
        reply->deleteLater();
        if (httpStatus == 409) {
            emit failed(QStringLiteral("语音服务正忙，请稍后重试"));
            return;
        }
        if (err != QNetworkReply::NoError && data.isEmpty()) {
            emit failed(QStringLiteral("合成失败：%1").arg(reply->errorString()));
            return;
        }
        if (data.startsWith("RIFF")) {
            const QByteArray wav = normalizeWav(data);
            emit status(QStringLiteral("合成完成（%1 KB）").arg(wav.size() / 1024));
            emit synthesized(wav);
        } else {
            emit failed(QStringLiteral("合成失败：%1").arg(QString::fromUtf8(data.left(300))));
        }
    });
}

// 系统语音（SAPI）：调用 Windows 自带的 System.Speech 合成到 WAV，
// 不依赖任何外部模型，别人下载仓库后也能直接用。
void TtsService::synthesizeWindows(const QString &text)
{
    if (text.trimmed().isEmpty()) {
        emit failed(QStringLiteral("文本为空"));
        return;
    }
    const QString dir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cache"));
    QDir().mkpath(dir);
    const QString txtPath = QDir(dir).filePath(QStringLiteral("tts_text.txt"));
    const QString wavPath = QDir(dir).filePath(QStringLiteral("tts_sapi.wav"));
    QFile::remove(wavPath);
    QFile f(txtPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        emit failed(QStringLiteral("无法写入临时文本：%1").arg(txtPath));
        return;
    }
    f.write(text.toUtf8());
    f.close();

    emit status(QStringLiteral("正在用系统语音合成…"));
    const QString script =
        QStringLiteral("Add-Type -AssemblyName System.Speech;"
                       "$t=[IO.File]::ReadAllText('%1',[Text.Encoding]::UTF8);"
                       "$s=New-Object System.Speech.Synthesis.SpeechSynthesizer;"
                       "$s.SetOutputToWaveFile('%2');"
                       "$s.Speak($t);"
                       "$s.Dispose()")
            .arg(txtPath, wavPath);

    QProcess proc;
    proc.start(QStringLiteral("powershell"),
               {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                QStringLiteral("-ExecutionPolicy"), QStringLiteral("Bypass"),
                QStringLiteral("-Command"), script});
    if (!proc.waitForStarted(5000)) {
        emit failed(QStringLiteral("无法启动 PowerShell，系统语音不可用"));
        return;
    }
    if (!proc.waitForFinished(180000)) {
        proc.kill();
        emit failed(QStringLiteral("系统语音合成超时"));
        return;
    }
    QFile wav(wavPath);
    if (!wav.exists() || !wav.open(QIODevice::ReadOnly)) {
        const QString err = QString::fromLocal8Bit(proc.readAllStandardError()).trimmed().right(300);
        emit failed(QStringLiteral("系统语音合成失败：%1").arg(err.isEmpty() ? QStringLiteral("没有生成音频") : err));
        return;
    }
    const QByteArray data = normalizeWav(wav.readAll());
    wav.close();
    if (data.size() < 100) {
        emit failed(QStringLiteral("系统语音没有输出音频，请确认系统已安装语音包"));
        return;
    }
    emit status(QStringLiteral("合成完成（%1 KB）").arg(data.size() / 1024));
    emit synthesized(data);
}

// ============================================================
//  对话框
// ============================================================

TtsDialog::TtsDialog(TtsService *service, const QString &text, const QString &speaker,
                     QWidget *parent)
    : QDialog(parent), m_service(service), m_speaker(speaker)
{
    setWindowTitle(speaker.isEmpty() ? QStringLiteral("语音合成")
                                     : QStringLiteral("语音合成 - %1").arg(speaker));
    resize(620, 600);
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;
    QSettings settings(settingsPath(), QSettings::IniFormat);

    m_engine = new QComboBox(this);
    m_engine->addItem(QStringLiteral("Windows 系统语音（免安装，任意电脑可用）"), QStringLiteral("sapi"));
    m_engine->addItem(QStringLiteral("Breeze 本地模型（音质更好，需自备模型）"), QStringLiteral("breeze"));
    const QString engine = settings.value(QStringLiteral("tts/engine"),
                                          QStringLiteral("sapi")).toString();
    m_engine->setCurrentIndex(engine == QStringLiteral("breeze") ? 1 : 0);
    form->addRow(QStringLiteral("语音引擎"), m_engine);

    auto *dirRow = new QHBoxLayout;
    m_dirEdit = new QLineEdit(this);
    m_dirEdit->setText(TtsService::breezeRoot());
    m_dirEdit->setPlaceholderText(QStringLiteral("Breeze 安装目录（含 app/breeze-server.exe 与 .gguf 模型）"));
    m_browseBtn = new QPushButton(QStringLiteral("浏览…"), this);
    dirRow->addWidget(m_dirEdit, 1);
    dirRow->addWidget(m_browseBtn);
    form->addRow(QStringLiteral("模型目录"), dirRow);

    m_text = new QPlainTextEdit(this);
    m_text->setPlainText(text);
    m_text->setMinimumHeight(170);
    form->addRow(QStringLiteral("台词文本"), m_text);

    m_instruction = new QLineEdit(this);
    m_instruction->setText(settings.value(QStringLiteral("tts/instruction"),
                                          QStringLiteral("A warm, thoughtful young woman with a clear, calm delivery."))
                               .toString());
    form->addRow(QStringLiteral("音色描述"), m_instruction);

    m_cfg = new QDoubleSpinBox(this);
    m_cfg->setRange(1.0, 4.0);
    m_cfg->setSingleStep(0.5);
    m_cfg->setValue(settings.value(QStringLiteral("tts/cfg"), 1.0).toDouble());
    form->addRow(QStringLiteral("语气强度 cfg"), m_cfg);

    m_seed = new QSpinBox(this);
    m_seed->setRange(0, 999999);
    m_seed->setValue(settings.value(QStringLiteral("tts/seed"), 42).toInt());
    form->addRow(QStringLiteral("随机种子"), m_seed);

    layout->addLayout(form);

    auto *row = new QHBoxLayout;
    m_startBtn = new QPushButton(QStringLiteral("启动语音服务"), this);
    m_synthBtn = new QPushButton(QStringLiteral("合成语音"), this);
    m_playBtn = new QPushButton(QStringLiteral("试听"), this);
    m_playBtn->setEnabled(false);
    row->addWidget(m_startBtn);
    row->addWidget(m_synthBtn);
    row->addWidget(m_playBtn);
    layout->addLayout(row);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setStyleSheet(QStringLiteral("color:#9aa4b8;"));
    layout->addWidget(m_status);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("使用此语音"));
    buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
    buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
    layout->addWidget(buttons);

    m_player = new QMediaPlayer(this);
    m_audioOut = new QAudioOutput(this);
    m_player->setAudioOutput(m_audioOut);
    connect(m_player, &QMediaPlayer::errorOccurred, this,
            [this](QMediaPlayer::Error err, const QString &message) {
                if (err != QMediaPlayer::NoError)
                    m_status->setText(QStringLiteral("试听失败：%1").arg(message));
            });

    connect(buttons, &QDialogButtonBox::accepted, this, [this, buttons] {
        if (m_audio.isEmpty()) {
            buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("tts/instruction"), m_instruction->text());
        s.setValue(QStringLiteral("tts/cfg"), m_cfg->value());
        s.setValue(QStringLiteral("tts/seed"), m_seed->value());
        s.setValue(QStringLiteral("tts/engine"), m_engine->currentData().toString());
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_engine, QOverload<int>::of(&QComboBox::currentIndexChanged), this,
            [this](int) { updateEngineUi(); });
    connect(m_browseBtn, &QPushButton::clicked, this, [this] {
        const QString dir = QFileDialog::getExistingDirectory(
            this, QStringLiteral("选择 Breeze TTS 安装目录"), m_dirEdit->text());
        if (dir.isEmpty())
            return;
        m_dirEdit->setText(dir);
        TtsService::setBreezeRoot(dir);
        updateStatus();
    });

    connect(m_startBtn, &QPushButton::clicked, this, [this] {
        m_status->setText(QStringLiteral("正在启动 Breeze TTS…"));
        m_service->startServer();
    });
    connect(m_synthBtn, &QPushButton::clicked, this, [this] {
        if (m_engine->currentData().toString() == QStringLiteral("sapi")) {
            synth();
            return;
        }
        if (!m_service->ready() && !m_service->detect()) {
            m_autoSynth = true;
            m_status->setText(QStringLiteral("服务未运行，先启动服务…"));
            m_service->startServer();
            setBusy(true);
            return;
        }
        synth();
    });
    connect(m_playBtn, &QPushButton::clicked, this, [this] {
        if (m_audio.isEmpty())
            return;
        const QString dir = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("cache"));
        QDir().mkpath(dir);
        const QString path = QDir(dir).filePath(QStringLiteral("tts_preview.wav"));
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            m_status->setText(QStringLiteral("无法写入试听文件：%1").arg(path));
            return;
        }
        f.write(m_audio);
        f.close();
#ifdef Q_OS_WIN
        // 部分机器上 Qt 的音频后端打不开设备（AUDCLNT_E_DEVICE_IN_USE），
        // 先用系统 PlaySound 播放合成结果，失败再退回 QMediaPlayer。
        if (PlaySoundW(reinterpret_cast<const wchar_t *>(path.utf16()), nullptr,
                       SND_FILENAME | SND_ASYNC | SND_NODEFAULT)) {
            m_status->setText(QStringLiteral("正在播放试听…"));
            return;
        }
#endif
        m_player->setSource(QUrl::fromLocalFile(path));
        m_player->play();
        m_status->setText(QStringLiteral("正在播放试听…"));
    });

    connect(m_service, &TtsService::status, this, [this](const QString &s) {
        if (isVisible())
            m_status->setText(s);
    });
    connect(m_service, &TtsService::readyChanged, this, [this](bool ready, int port) {
        if (ready) {
            m_status->setText(QStringLiteral("服务已就绪（端口 %1）").arg(port));
            if (m_autoSynth) {
                m_autoSynth = false;
                synth();
            }
        } else {
            m_status->setText(QStringLiteral("服务未运行"));
        }
    });
    connect(m_service, &TtsService::synthesized, this, [this, buttons](const QByteArray &wav) {
        m_audio = wav;
        setBusy(false);
        m_playBtn->setEnabled(true);
        buttons->button(QDialogButtonBox::Ok)->setEnabled(true);
        m_status->setText(QStringLiteral("合成完成，可试听后使用（%1 KB）").arg(wav.size() / 1024));
    });
    connect(m_service, &TtsService::failed, this, [this](const QString &err) {
        setBusy(false);
        m_status->setText(err);
    });

    updateEngineUi();
}

void TtsDialog::updateEngineUi()
{
    const bool breeze = m_engine->currentData().toString() == QStringLiteral("breeze");
    m_dirEdit->setEnabled(breeze);
    m_browseBtn->setEnabled(breeze);
    m_startBtn->setEnabled(breeze);
    m_instruction->setEnabled(breeze);
    m_cfg->setEnabled(breeze);
    m_seed->setEnabled(breeze);
    updateStatus();
}

void TtsDialog::updateStatus()
{
    if (m_engine->currentData().toString() == QStringLiteral("sapi")) {
        m_status->setText(QStringLiteral("使用 Windows 系统语音，不需要任何模型文件，音色取决于系统已装的语音包"));
        return;
    }
    if (!TtsService::breezeAvailable()) {
        m_status->setText(QStringLiteral("未找到 Breeze 模型：点「浏览…」选择安装目录，或把引擎切换为「Windows 系统语音」"));
        return;
    }
    if (m_service->ready())
        m_status->setText(QStringLiteral("Breeze 已就绪（端口 %1）").arg(m_service->port()));
    else
        m_status->setText(QStringLiteral("Breeze 未运行：点「合成语音」会自动启动（首次加载模型约 30-40 秒）"));
}

void TtsDialog::setBusy(bool busy)
{
    m_synthBtn->setEnabled(!busy);
    m_startBtn->setEnabled(!busy && m_engine->currentData().toString() == QStringLiteral("breeze"));
    m_synthBtn->setText(busy ? QStringLiteral("合成中…") : QStringLiteral("合成语音"));
}

void TtsDialog::synth()
{
    if (m_text->toPlainText().trimmed().isEmpty()) {
        m_status->setText(QStringLiteral("请先输入台词文本"));
        return;
    }
    m_audio.clear();
    m_playBtn->setEnabled(false);
    setBusy(true);
    m_status->setText(QStringLiteral("正在合成，请稍候…"));
    if (m_engine->currentData().toString() == QStringLiteral("sapi"))
        m_service->synthesizeWindows(m_text->toPlainText());
    else
        m_service->synthesize(m_text->toPlainText(), m_instruction->text(), m_cfg->value(),
                              m_seed->value());
}
