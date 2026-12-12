#include "Tts.h"

#include "Theme.h"

#include <QAudioOutput>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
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

namespace {
const QString kBreezeRoot = QStringLiteral("F:\\Breeze-TTS-2");
const QString kBreezeExe = QStringLiteral("F:\\Breeze-TTS-2\\app\\breeze-server.exe");
const QString kBreezeModel = QStringLiteral("F:\\Breeze-TTS-2\\breeze-tts-2-f16.gguf");

QString settingsPath()
{
    return QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("settings.ini"));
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
    if (!QFileInfo::exists(kBreezeExe) || !QFileInfo::exists(kBreezeModel)) {
        emit failed(QStringLiteral("未找到 Breeze TTS：%1").arg(kBreezeRoot));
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
    m_server->setProgram(kBreezeExe);
    m_server->setArguments({kBreezeModel, QStringLiteral("--host"), QStringLiteral("127.0.0.1"),
                            QStringLiteral("--port"), QString::number(port),
                            QStringLiteral("--te-cpu")});
    m_server->setWorkingDirectory(QDir(kBreezeRoot).filePath(QStringLiteral("app")));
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
            emit status(QStringLiteral("合成完成（%1 KB）").arg(data.size() / 1024));
            emit synthesized(data);
        } else {
            emit failed(QStringLiteral("合成失败：%1").arg(QString::fromUtf8(data.left(300))));
        }
    });
}

// ============================================================
//  对话框
// ============================================================
TtsDialog::TtsDialog(TtsService *service, const QString &text, const QString &speaker,
                     QWidget *parent)
    : QDialog(parent), m_service(service), m_speaker(speaker)
{
    setWindowTitle(speaker.isEmpty() ? QStringLiteral("Breeze 语音合成")
                                     : QStringLiteral("Breeze 语音合成 - %1").arg(speaker));
    resize(560, 520);
    setModal(true);

    auto *layout = new QVBoxLayout(this);
    auto *form = new QFormLayout;

    m_text = new QPlainTextEdit(this);
    m_text->setPlainText(text);
    m_text->setMinimumHeight(170);
    form->addRow(QStringLiteral("台词文本"), m_text);

    m_instruction = new QLineEdit(this);
    QSettings settings(settingsPath(), QSettings::IniFormat);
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

    connect(buttons, &QDialogButtonBox::accepted, this, [this, buttons] {
        if (m_audio.isEmpty()) {
            buttons->button(QDialogButtonBox::Ok)->setEnabled(false);
            return;
        }
        QSettings s(settingsPath(), QSettings::IniFormat);
        s.setValue(QStringLiteral("tts/instruction"), m_instruction->text());
        s.setValue(QStringLiteral("tts/cfg"), m_cfg->value());
        s.setValue(QStringLiteral("tts/seed"), m_seed->value());
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    connect(m_startBtn, &QPushButton::clicked, this, [this] {
        m_status->setText(QStringLiteral("正在启动 Breeze TTS…"));
        m_service->startServer();
    });
    connect(m_synthBtn, &QPushButton::clicked, this, [this] {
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
        if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            return;
        f.write(m_audio);
        f.close();
        m_player->setSource(QUrl::fromLocalFile(path));
        m_player->play();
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

    updateStatus();
}

void TtsDialog::updateStatus()
{
    if (m_service->ready())
        m_status->setText(QStringLiteral("服务已就绪（端口 %1）").arg(m_service->port()));
    else
        m_status->setText(QStringLiteral("服务未运行：点击「启动语音服务」，或直接点「合成语音」自动启动"));
}

void TtsDialog::setBusy(bool busy)
{
    m_synthBtn->setEnabled(!busy);
    m_startBtn->setEnabled(!busy);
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
    m_service->synthesize(m_text->toPlainText(), m_instruction->text(), m_cfg->value(),
                          m_seed->value());
}
