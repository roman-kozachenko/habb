/*
 * habb — Home Assistant for BlackBerry 10.
 * The bar's Qnx/Cascades entry point: the launcher forks /bin/cascades and
 * calls this exported main() (Tengram's pattern).
 */
#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/QmlDocument>

#include "habb.h"

using namespace bb::cascades;

Q_DECL_EXPORT int main(int argc, char **argv)
{
    Application app(argc, argv);

    HaClient ha(&app);

    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(&app);
    if (!qml || qml->hasErrors())
        return 1;
    qml->setContextProperty("ha", &ha);
    AbstractPane *root = qml->createRootObject<AbstractPane>();
    if (!root)
        return 1;
    app.setScene(root);
    ha.attachRoot(root); // C++ drives the login sheet open/close
    ha.init(); // load or ask for credentials after the scene is up

    return Application::exec();
}
