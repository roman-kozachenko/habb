/*
 * habb — Home Assistant for BlackBerry 10.
 * The bar's Qnx/Cascades entry point: the launcher forks /bin/cascades and
 * calls this exported main() (Tengram's pattern).
 */
#include <bb/cascades/AbstractPane>
#include <bb/cascades/Application>
#include <bb/cascades/QmlDocument>

#include <QDeclarativeContext>
#include <QDeclarativeEngine>

#include "habb.h"

using namespace bb::cascades;

Q_DECL_EXPORT int main(int argc, char **argv)
{
    Application app(argc, argv);

    HaClient ha(&app);

    // Publish the client on the ROOT context of the shared declarative
    // engine: contexts derived from it all see it, including the isolated
    // ListItemComponent delegate contexts (document-level context properties
    // do not reach them).
    QmlDocument::defaultDeclarativeEngine()->rootContext()
            ->setContextProperty("ha", &ha);

    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(&app);
    if (!qml || qml->hasErrors())
        return 1;
    AbstractPane *root = qml->createRootObject<AbstractPane>();
    if (!root)
        return 1;
    app.setScene(root);
    ha.attachRoot(root); // C++ drives the login sheet open/close
    ha.init(); // load or ask for credentials after the scene is up

    return Application::exec();
}
