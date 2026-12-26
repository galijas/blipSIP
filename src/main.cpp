#include "PhoneManager.h"
#include "SingleInstance.h"
#include "SipEngine.h"
#include "ui/Icons.h"
#include "ui/MainWindow.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QMessageBox>
#include <QStandardPaths>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    app.setApplicationName("blipSIP");
    app.setApplicationVersion(BLIPSIP_VERSION);
    app.setStyle("Fusion");
    app.setDesktopFileName("blipsip"); // lets Linux desktops find the icon
    app.setWindowIcon(appIcon());

    QCommandLineParser args;
    args.setApplicationDescription("Lightweight SIP softphone for testing.");
    args.addHelpOption();
    args.addVersionOption();
    const QCommandLineOption configDir("config-dir", "Keep settings in <dir> instead of the default place.", "dir",
                                       QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/blipSIP");
    const QCommandLineOption nullAudio("null-audio", "Never open the microphone or speakers.");
    const QCommandLineOption verbose("verbose", "Print SIP messages and debug output to the terminal.");
    args.addOptions({configDir, nullAudio, verbose});
    args.process(app);

    SingleInstance instance(args.value(configDir));
    if (!instance.acquire())
        return 0; // the running copy comes to the front instead

    SipEngine engine;
    QString error;
    if (!engine.start({args.isSet(nullAudio), args.isSet(verbose)}, &error)) {
        QMessageBox::critical(nullptr, "blipSIP", "blipSIP couldn't start its SIP engine:\n" + error);
        return 1;
    }

    PhoneManager manager(&engine, args.value(configDir));
    MainWindow window(&manager);
    QObject::connect(&instance, &SingleInstance::activationRequested, &window, &MainWindow::comeForward);
    manager.load();
    window.show();
    const int result = app.exec();
    engine.shutdown(); // unregister while the phones still exist
    return result;
}
