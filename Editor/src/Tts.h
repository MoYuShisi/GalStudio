#pragma once

#include <QByteArray>
#include <QDialog>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class QProcess;
class QTimer;
class QLabel;
class QComboBox;
class QPlainTextEdit;
class QLineEdit;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QMediaPlayer;
class QAudioOutput;

// Breeze TTS 本地服务管理
class TtsService : public QObject
{
    Q_OBJECT
public:
    explicit TtsService(QObject *parent = nullptr);

    bool ready() const { return m_port > 0; }
    int port() const { return m_port; }
    void setPort(int port) { m_port = port; }

    bool detect();          // 探测已运行的服务（阻塞很短）
    void startServer();     // 启动 breeze-server
    void synthesize(const QString &text, const QString &instruction, double cfgScale, int seed);
    void synthesizeWindows(const QString &text);   // 系统语音（SAPI），无需下载模型

    // Breeze 安装目录 / 模型是否齐全；目录可在「语音合成」对话框里选择并记住
    static QString breezeRoot();
    static void setBreezeRoot(const QString &dir);
    static bool breezeAvailable();

signals:
    void status(const QString &text);
    void readyChanged(bool ready, int port);
    void synthesized(const QByteArray &wav);
    void failed(const QString &error);

private:
    void pollHealth();
    void onHealthReply();
    static bool probePort(int port);

    QNetworkAccessManager *m_net = nullptr;
    QProcess *m_server = nullptr;
    QTimer *m_pollTimer = nullptr;
    int m_port = 0;
    int m_pollTries = 0;
    int m_synthRetries = 0;
};

// 语音合成对话框
class TtsDialog : public QDialog
{
    Q_OBJECT
public:
    TtsDialog(TtsService *service, const QString &text, const QString &speaker,
              QWidget *parent = nullptr);

    QByteArray audio() const { return m_audio; }

private:
    void synth();
    void setBusy(bool busy);
    void updateStatus();
    void updateEngineUi();

    TtsService *m_service;
    QComboBox *m_engine = nullptr;
    QLineEdit *m_dirEdit = nullptr;
    QPushButton *m_browseBtn = nullptr;
    QPlainTextEdit *m_text = nullptr;
    QLineEdit *m_instruction = nullptr;
    QDoubleSpinBox *m_cfg = nullptr;
    QSpinBox *m_seed = nullptr;
    QLabel *m_status = nullptr;
    QPushButton *m_startBtn = nullptr;
    QPushButton *m_synthBtn = nullptr;
    QPushButton *m_playBtn = nullptr;
    QByteArray m_audio;
    QMediaPlayer *m_player = nullptr;
    QAudioOutput *m_audioOut = nullptr;
    QString m_speaker;
    bool m_autoSynth = false;
};
