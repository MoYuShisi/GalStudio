#include "Exporter.h"

#include "ProjectStore.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QInputDialog>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QProcessEnvironment>
#include <QProgressDialog>
#include <QRegularExpression>
#include <QThread>
#include <QWidget>

namespace {

QString parentRoot()
{
    return QFileInfo(QCoreApplication::applicationDirPath()).absolutePath();
}

QString playerProject()
{
    return QDir(parentRoot()).filePath(QStringLiteral("Player/GalPlayer.csproj"));
}

QString templateDir()
{
    return QDir(parentRoot()).filePath(QStringLiteral("Export/PlayerTemplate"));
}

void copyDirRecursive(const QString &src, const QString &dst)
{
    QDir().mkpath(dst);
    QDirIterator it(src, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        const QFileInfo info(path);
        const QString rel = QDir(src).relativeFilePath(path);
        const QString target = QDir(dst).filePath(rel);
        if (info.isDir()) {
            QDir().mkpath(target);
        } else {
            QDir().mkpath(QFileInfo(target).absolutePath());
            QFile::remove(target);
            QFile::copy(path, target);
        }
    }
}

QString safeFileName(const QString &name)
{
    QString out = name;
    out.replace(QRegularExpression(QStringLiteral(R"([\\/:*?"<>|])")), QStringLiteral("_"));
    return out.trimmed().isEmpty() ? QStringLiteral("GalGame") : out.trimmed();
}

} // namespace

namespace GalExporter {

bool exportGame(QWidget *parent, ProjectStore *store, QString *outDirResult, QString *error)
{
    if (!store)
        return false;

    const QString base = QFileDialog::getExistingDirectory(
        parent, QStringLiteral("选择导出目录"), QDir::homePath());
    if (base.isEmpty())
        return false;

    bool ok = false;
    const QString rawName = QInputDialog::getText(parent, QStringLiteral("导出游戏"),
                                                  QStringLiteral("游戏名称："), QLineEdit::Normal,
                                                  store->project.name, &ok);
    if (!ok)
        return false;
    const QString gameName = safeFileName(rawName);
    const QString outDir = QDir(base).filePath(gameName);

    if (QDir(outDir).exists() && !QDir(outDir).isEmpty()) {
        if (QMessageBox::question(parent, QStringLiteral("目录已存在"),
                                  QStringLiteral("目录「%1」非空，是否清空后重新导出？").arg(outDir))
            != QMessageBox::Yes)
            return false;
        QDir(outDir).removeRecursively();
    }
    QDir().mkpath(outDir);

    QProgressDialog progress(QStringLiteral("准备导出…"), QString(), 0, 0, parent);
    progress.setWindowTitle(QStringLiteral("导出游戏"));
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    progress.setCancelButton(nullptr);
    progress.show();
    QCoreApplication::processEvents();

    QString tmpl = templateDir();
    const QString playerExe = QDir(tmpl).filePath(QStringLiteral("GalPlayer.exe"));
    if (!QFileInfo::exists(playerExe)) {
        if (!QFileInfo::exists(playerProject())) {
            if (error)
                *error = QStringLiteral("缺少播放器工程：%1").arg(playerProject());
            return false;
        }
        progress.setLabelText(QStringLiteral("首次导出：正在编译游戏播放器（需要几分钟）…"));
        QCoreApplication::processEvents();
        QDir().mkpath(tmpl);
        QProcess proc;
        proc.setWorkingDirectory(parentRoot());
        proc.setProgram(QStringLiteral("dotnet"));
        proc.setArguments({QStringLiteral("publish"), playerProject(), QStringLiteral("-c"),
                           QStringLiteral("Release"), QStringLiteral("-r"),
                           QStringLiteral("win-x64"), QStringLiteral("--self-contained"),
                           QStringLiteral("true"), QStringLiteral("-o"), tmpl});
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        const QString toolsDir = QDir(parentRoot()).filePath(QStringLiteral(".tools"));
        env.insert(QStringLiteral("NUGET_PACKAGES"), QDir(toolsDir).filePath(QStringLiteral("nuget")));
        env.insert(QStringLiteral("DOTNET_CLI_HOME"), QDir(toolsDir).filePath(QStringLiteral("dotnet-home")));
        env.insert(QStringLiteral("DOTNET_SKIP_FIRST_TIME_EXPERIENCE"), QStringLiteral("1"));
        env.insert(QStringLiteral("DOTNET_CLI_TELEMETRY_OPTOUT"), QStringLiteral("1"));
        proc.setProcessEnvironment(env);
        proc.start();
        if (!proc.waitForStarted(10000)) {
            if (error)
                *error = QStringLiteral("无法启动 dotnet，请确认已安装 .NET SDK");
            return false;
        }
        while (proc.state() != QProcess::NotRunning) {
            QCoreApplication::processEvents();
            QThread::msleep(80);
        }
        if (!QFileInfo::exists(playerExe)) {
            const QString log = QString::fromLocal8Bit(proc.readAllStandardError())
                                + QString::fromLocal8Bit(proc.readAllStandardOutput());
            if (error)
                *error = QStringLiteral("播放器编译失败：\n%1").arg(log.right(1500));
            return false;
        }
    }

    progress.setLabelText(QStringLiteral("正在复制游戏运行时…"));
    QCoreApplication::processEvents();
    copyDirRecursive(tmpl, outDir);

    // 重命名主程序
    const QString exePath = QDir(outDir).filePath(QStringLiteral("GalPlayer.exe"));
    const QString finalExe = QDir(outDir).filePath(gameName + QStringLiteral(".exe"));
    if (QFileInfo::exists(exePath)) {
        QFile::remove(finalExe);
        QFile::rename(exePath, finalExe);
    }

    progress.setLabelText(QStringLiteral("正在写入工程文件…"));
    QCoreApplication::processEvents();
    const QString galPath = QDir(outDir).filePath(gameName + QStringLiteral(".gal"));
    if (!projectSave(galPath, store->project, error))
        return false;

    // 图标
    const QString icon = QDir(parentRoot()).filePath(QStringLiteral("Resources/icon.ico"));
    if (QFileInfo::exists(icon))
        QFile::copy(icon, QDir(outDir).filePath(QStringLiteral("icon.ico")));

    progress.close();
    if (outDirResult)
        *outDirResult = outDir;
    return true;
}

} // namespace GalExporter
