#include "MainWindow.h"
#include "Theme.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>

namespace {

QMutex g_logMutex;

void fileMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &msg)
{
    QMutexLocker locker(&g_logMutex);
    const QString path = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("editor.log"));
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    const char *level = "INFO";
    if (type == QtMsgType::QtWarningMsg)
        level = "WARN";
    else if (type == QtMsgType::QtCriticalMsg || type == QtMsgType::QtFatalMsg)
        level = "ERROR";
    else if (type == QtMsgType::QtDebugMsg)
        level = "DEBUG";
    const QString line = QStringLiteral("[%1] [%2] %3\n")
                             .arg(QDateTime::currentDateTime().toString(Qt::ISODate), level, msg);
    f.write(line.toUtf8());
}

} // namespace

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("GalStudio"));
    app.setOrganizationName(QStringLiteral("GalStudio"));
    app.setApplicationVersion(QStringLiteral("2.0"));

    qInstallMessageHandler(fileMessageHandler);
    Theme::apply(app);

    MainWindow window;
    window.showMaximized();
    if (argc > 1)
        window.openFile(QString::fromLocal8Bit(argv[1]));
    return app.exec();
}
