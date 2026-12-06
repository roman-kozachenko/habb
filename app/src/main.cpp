/*
 * habb — Home Assistant for BlackBerry 10.
 * The bar's Qnx/Cascades entry point: the launcher forks /bin/cascades and
 * calls this exported main() (Tengram's pattern).
 */
#include <bb/cascades/AbstractPane>
#include <bb/cascades/ActionItem>
#include <bb/cascades/Application>
#include <bb/cascades/Menu>
#include <bb/cascades/QmlDocument>

#include <QDeclarativeContext>
#include <QDeclarativeEngine>

#include "habb.h"

using namespace bb::cascades;

// The swipe-down application menu (Clock-style Help/Settings row) is built
// here, not in QML: MenuDefinition as a QML child or attached property is
// rejected by the Qt 4.8 QML parser of this NDK (both variants were tried
// and crashed on load).
static void createAppMenu(HaClient *ha, QObject *parent)
{
    // one "Reload" refreshes both the entity states and the dashboard layout
    ActionItem *reload = ActionItem::create()
            .title("Reload").imageSource(QUrl("asset:///images/reload.png"))
            .parent(parent);
    ActionItem *about = ActionItem::create()
            .title("About").imageSource(QUrl("asset:///images/information.png"))
            .parent(parent);
    ActionItem *settings = ActionItem::create()
            .title("Settings").imageSource(QUrl("asset:///images/gear.png"))
            .parent(parent);
    ActionItem *statusBar = ActionItem::create()
            .title(ha->statusBarVisible() ? "Hide status bar" : "Show status bar")
            .imageSource(QUrl("asset:///images/reload.png"))
            .parent(parent);
    ActionItem *logout = ActionItem::create()
            .title("Log out").imageSource(QUrl("asset:///images/logout.png"))
            .parent(parent);
    QObject::connect(statusBar, SIGNAL(triggered()), ha, SLOT(toggleStatusBar()));
    QObject::connect(reload, SIGNAL(triggered()), ha, SLOT(refresh()));
    QObject::connect(reload, SIGNAL(triggered()), ha, SLOT(reloadLayout()));
    QObject::connect(about, SIGNAL(triggered()), ha, SLOT(showAbout()));
    QObject::connect(settings, SIGNAL(triggered()), ha, SLOT(openSettings()));
    QObject::connect(logout, SIGNAL(triggered()), ha, SLOT(logout()));

    Menu *menu = Menu::create().parent(parent);
    menu->addAction(reload);
    menu->addAction(statusBar);
    menu->addAction(about);
    menu->addAction(settings);
    menu->addAction(logout);
    Application::instance()->setMenu(menu);
}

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
    createAppMenu(&ha, &app);
    ha.attachRoot(root); // C++ drives the login sheet open/close
    ha.init(); // load or ask for credentials after the scene is up

    return Application::exec();
}
