#include "TestHelpers.h"

#include "multipack/config/ConfigDefaults.h"
#include "multipack/config/SettingsManager.h"
#include "multipack/core/GlobalState.h"
#include "multipack/database/DatabaseManager.h"
#include "multipack/network/XmlRpcServer.h"
#include "multipack/ui/DisplayScale.h"
#include "multipack/ui/MainWindow.h"
#include "multipack/ui/InputValidation.h"
#include "multipack/ui/Theme.h"
#include "multipack/ui/VisualizationWidget.h"

#include "multipack/system/AutoUpdater.h"
#include "multipack/message/StatusManager.h"
#include <QSpinBox>
#include <QListView>
#include <QSignalBlocker>
#include <QLocalServer>
#include <QLocalSocket>
#include <QInputDialog>
#include <QAbstractButton>
#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFontDatabase>
#include <QFontInfo>
#include <QLibraryInfo>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSet>
#include <QStackedWidget>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest/QtTest>

#include <memory>

using multipack::config::SettingsManager;
using multipack::core::GlobalState;
using multipack::database::DatabaseManager;
using multipack::database::SaveResult;
using multipack::network::XmlRpcServer;
using multipack::ui::MainWindow;

class MainWindowIntegrationTest : public QObject
{
    Q_OBJECT

private slots:
    void immutableUpdateRetryAndOperatorMessages();
    void selectedStartLayerReachesRpcAfterRobotStart();
    void failedPaletteLoadKeepsSuggestionsVisible();
    void successfulPaletteLoadClosesSuggestions();
    void startAndStopServerFromUi();
    void themeIsAppliedToTheWindow();
    void themeBringsItsTypefaceAndKeepsToItsTypeScale();
    void displayScaleFitsTheDesignToThePanel();
    void experimentalButtonIsReplacedByPlansTab();
    void planListFollowsDatabaseChanges();
    void navigationSwitchesPagesAndLocksRobotUntilPlanLoaded();
    void qrCodeTabIsHiddenWithoutPlanner();
    void operatorTextsAvoidPlannerJargon();
    void ur20NoticeBarOffersPaletteRelease();
};

namespace {

/// A main window on a temporary database with one plan ("sample").
struct UiFixture {
    QTemporaryDir dir;
    DatabaseManager database;
    SettingsManager settings;
    std::unique_ptr<MainWindow> window;

    bool start(const QString& urModel = QStringLiteral("UR10"))
    {
        qputenv("MULTIPACK_DISABLE_ROBOT_STATUS_MONITOR", "1");
        GlobalState::instance().clear();
        if (!dir.isValid() || !database.open(dir.filePath("palettes.db"))
            || database.savePaletteData(testhelpers::makeSamplePaletteData()) != SaveResult::Inserted) {
            return false;
        }
        settings.resetToDefaults();
        settings.setValue(multipack::config::Keys::INFO_UR_MODEL, urModel);
        window = std::make_unique<MainWindow>();
        window->setSettingsManager(&settings);
        window->setDatabaseManager(&database);
        window->setGlobalState(&GlobalState::instance());
        window->show();
        return true;
    }

    template <typename T>
    T* find(const char* name) const { return window->findChild<T*>(QString::fromLatin1(name)); }

    QString currentPage() const
    {
        auto* stack = find<QStackedWidget>("stackedWidget");
        return stack && stack->currentWidget() ? stack->currentWidget()->objectName() : QString();
    }

    void loadSamplePlan() const
    {
        find<QLineEdit>("EingabePallettenplan")->setText("sample");
        QTest::mouseClick(find<QPushButton>("LadePallettenplan"), Qt::LeftButton);
    }
};

/// Press @p buttonText in the next modal dialog. The dialog runs a nested
/// event loop (exec()), so the answer has to be armed before it opens.
std::shared_ptr<bool> answerNextModalDialog(const QString& buttonText)
{
    auto answered = std::make_shared<bool>(false);
    auto* timer = new QTimer(qApp);
    timer->setInterval(20);
    QObject::connect(timer, &QTimer::timeout, timer, [timer, buttonText, answered]() {
        QWidget* modal = QApplication::activeModalWidget();
        if (!modal) {
            return;
        }
        for (QAbstractButton* button : modal->findChildren<QAbstractButton*>()) {
            if (button->text() == buttonText) {
                timer->stop();
                timer->deleteLater();
                *answered = true;
                button->click();
                return;
            }
        }
    });
    timer->start();
    return answered;
}

} // namespace

void MainWindowIntegrationTest::startAndStopServerFromUi()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    qputenv("MULTIPACK_DISABLE_ROBOT_STATUS_MONITOR", "1");

    GlobalState::instance().clear();

    DatabaseManager database;
    QVERIFY(database.open(tempDir.filePath("palettes.db")));
    QCOMPARE(database.savePaletteData(testhelpers::makeSamplePaletteData()), SaveResult::Inserted);

    SettingsManager settings;
    settings.resetToDefaults();
    settings.setValue(multipack::config::Keys::SERVER_PORT, static_cast<int>(testhelpers::findFreePort()));

    XmlRpcServer server;
    server.setDatabaseManager(&database);
    server.setGlobalState(&GlobalState::instance());
    server.registerStandardMethods();

    MainWindow window;
    window.setSettingsManager(&settings);
    window.setDatabaseManager(&database);
    window.setGlobalState(&GlobalState::instance());
    window.setXmlRpcServer(&server);
    window.show();

    auto* paletteInput = window.findChild<QLineEdit*>("EingabePallettenplan");
    auto* loadButton = window.findChild<QPushButton*>("LadePallettenplan");
    auto* startButton = window.findChild<QPushButton*>("ButtonDatenSenden");
    auto* stopButton = window.findChild<QPushButton*>("ButtonStopRPCServer");

    QVERIFY(paletteInput != nullptr);
    QVERIFY(loadButton != nullptr);
    QVERIFY(startButton != nullptr);
    QVERIFY(stopButton != nullptr);

    paletteInput->setText("sample");
    QTest::mouseClick(loadButton, Qt::LeftButton);
    QTRY_VERIFY(startButton->isEnabled());

    QTest::mouseClick(startButton, Qt::LeftButton);
    QTRY_VERIFY(server.isRunning());

    QTcpSocket socket;
    socket.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(server.port()));
    QVERIFY(socket.waitForConnected(5000));
    socket.disconnectFromHost();

    QTest::mouseClick(stopButton, Qt::LeftButton);
    QTRY_VERIFY(!server.isRunning());

    window.close();
    QTRY_VERIFY(!window.isVisible());
}

void MainWindowIntegrationTest::themeIsAppliedToTheWindow()
{
    UiFixture f;
    QVERIFY(f.start());

    // One shared stylesheet for the window (and the dialogs parented to it).
    const QString sheet = multipack::ui::Theme::styleSheet();
    QVERIFY(!sheet.isEmpty());
    QCOMPARE(f.window->styleSheet(), sheet);

    // Touch targets: the operator controls of the main page are finger-sized.
    for (const char* name : {"LadePallettenplan", "ButtonDatenSenden", "ButtonOpenParameterRoboter",
                             "navBetrieb", "navPlaene", "navRoboter", "ButtonSettings",
                             "pushButtonVolumeOnOff"}) {
        auto* button = f.find<QPushButton>(name);
        QVERIFY2(button, name);
        QVERIFY2(button->height() >= 48, name);
    }
    QVERIFY(f.find<QLineEdit>("EingabePallettenplan")->height() >= 48);
}

void MainWindowIntegrationTest::themeBringsItsTypefaceAndKeepsToItsTypeScale()
{
    namespace Theme = multipack::ui::Theme;
    UiFixture f;
    QVERIFY(f.start());

    // The typeface is bundled: the look does not depend on the panel's fonts.
    const QString family = QString::fromLatin1(Theme::FONT_FAMILY);
    QVERIFY2(QFontDatabase::families().contains(family), qPrintable(QFontDatabase::families().join(", ")));
    const QStringList styles = QFontDatabase::styles(family);
    for (const char* style : {"Medium", "SemiBold", "Bold"}) {
        QVERIFY2(styles.contains(QString::fromLatin1(style)), style);
    }
    for (const char* name : {"navBetrieb", "ButtonDatenSenden", "EingabePallettenplan", "label_GewichtInfo",
                             "plannerFinalsList"}) {
        auto* widget = f.find<QWidget>(name);
        QVERIFY2(widget, name);
        widget->ensurePolished();
        QCOMPARE(QFontInfo(widget->font()).family(), family);
    }

    // Five sizes, in the stylesheet as in the code.
    const QSet<int> scale{Theme::FONT_META, Theme::FONT_SECONDARY, Theme::FONT_TEXT, Theme::FONT_VALUE,
                          Theme::FONT_ACTION};
    QRegularExpressionMatchIterator sizes =
        QRegularExpression(QStringLiteral("font-size:\\s*(\\d+)px")).globalMatch(Theme::styleSheet());
    int rules = 0;
    while (sizes.hasNext()) {
        const int size = sizes.next().captured(1).toInt();
        QVERIFY2(scale.contains(size), qPrintable(QStringLiteral("font-size %1px is not on the type scale").arg(size)));
        ++rules;
    }
    QVERIFY(rules > 20);
}

void MainWindowIntegrationTest::displayScaleFitsTheDesignToThePanel()
{
    namespace Scale = multipack::ui::DisplayScale;

    // 1280x720 is the design; a 16:9 panel with more pixels shows it larger.
    QCOMPARE(Scale::factorFor(QSize(1280, 720)), 1.0);
    QCOMPARE(Scale::factorFor(QSize(1920, 1080)), 1.5);
    QCOMPARE(Scale::factorFor(QSize(3840, 2160)), 3.0);
    // Any other panel: the design fits in both directions, in steps of 0.05.
    QCOMPARE(Scale::factorFor(QSize(1280, 800)), 1.0);
    QCOMPARE(Scale::factorFor(QSize(1366, 768)), 1.05);
    QCOMPARE(Scale::factorFor(QSize(2560, 1080)), 1.5);
    // Never scaled down, and an unknown screen keeps the design size.
    QCOMPARE(Scale::factorFor(QSize(1024, 600)), 1.0);
    QCOMPARE(Scale::factorFor(QSize()), 1.0);

    // The kiosk window covers the (scaled) screen and is never smaller than the design.
    QCOMPARE(Scale::windowSizeFor(QSize(1280, 720)), QSize(1280, 720));
    QCOMPARE(Scale::windowSizeFor(QSize(1280, 800)), QSize(1280, 800));
    QCOMPARE(Scale::windowSizeFor(QSize(800, 600)), QSize(1280, 720));

    // The pages take up the room of a window that is larger than the design.
    UiFixture f;
    QVERIFY(f.start());
    auto* stack = f.find<QStackedWidget>("stackedWidget");
    auto* start = f.find<QPushButton>("ButtonDatenSenden");
    QVERIFY(stack && start);
    QTRY_COMPARE(f.window->size(), QSize(1280, 720));
    const int designHeight = stack->height();
    f.window->setFixedSize(Scale::windowSizeFor(QSize(1280, 800)));
    QTRY_COMPARE(stack->height(), designHeight + 80);
    QVERIFY(start->mapTo(f.window.get(), start->rect().bottomLeft()).y() < 800);
    QVERIFY(start->mapTo(f.window.get(), start->rect().bottomLeft()).y() > 720);
}

void MainWindowIntegrationTest::experimentalButtonIsReplacedByPlansTab()
{
    UiFixture f;
    QVERIFY(f.start());

    // No "Experimental" button anywhere, and no page-local back buttons.
    QVERIFY(!f.window->findChild<QWidget*>(QStringLiteral("openExperimentalTab")));
    for (QAbstractButton* button : f.window->findChildren<QAbstractButton*>()) {
        QVERIFY2(!button->text().contains(QStringLiteral("experimental"), Qt::CaseInsensitive),
                 qPrintable(button->objectName()));
        QVERIFY2(!button->objectName().startsWith(QStringLiteral("ButtonZurueck")),
                 qPrintable(button->objectName()));
    }

    // What the button opened is the "Pläne" tab: list, filters, preview, load.
    auto* plans = f.find<QPushButton>("navPlaene");
    auto* list = f.find<QListWidget>("plannerFinalsList");
    auto* load = f.find<QPushButton>("plannerLoadButton");
    QVERIFY(plans && list && load);
    QVERIFY(plans->isVisible());
    QVERIFY(!list->isVisible());
    QTest::mouseClick(plans, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("PlanLibrary"));
    QVERIFY(plans->isChecked());
    QVERIFY(list->isVisible());
    QCOMPARE(list->count(), 1);
    QVERIFY(f.find<QLineEdit>("lineEditFilterLength")->isVisible());
    QVERIFY(f.find<QWidget>("planPreviewFrame")->isVisible());

    // Nothing selected: nothing to load. Selecting a plan enables the button.
    QVERIFY(!load->isEnabled());
    list->setCurrentRow(0);
    QVERIFY(load->isEnabled());
    QVERIFY(load->height() >= 48);
    f.find<QPushButton>("deselectRobFile")->click();
    QVERIFY(list->selectedItems().isEmpty());
    QVERIFY(!load->isEnabled());

    // Loading the selected plan still returns to the operating page with it loaded.
    list->setCurrentRow(0);
    QTest::mouseClick(load, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("MainMenu"));
    QCOMPARE(GlobalState::instance().currentFileName(), QStringLiteral("sample.rob"));
}

void MainWindowIntegrationTest::planListFollowsDatabaseChanges()
{
    UiFixture f;
    QVERIFY(f.start());
    QTest::mouseClick(f.find<QPushButton>("navPlaene"), Qt::LeftButton);
    auto* list = f.find<QListWidget>("plannerFinalsList");
    auto* preview = f.window->findChild<multipack::ui::VisualizationWidget*>();
    auto* filterLength = f.find<QLineEdit>("lineEditFilterLength");
    QVERIFY(list && preview && filterLength);

    // A selected plan that gets new content is previewed again.
    list->setCurrentRow(0);
    const QImage before = preview->grab().toImage();
    auto changed = testhelpers::makeSamplePaletteData(QStringLiteral("sample.rob"), 1735689700000);
    changed.packageDimensions.length = 400;
    changed.packageDimensions.width = 300;
    changed.rawData[1] = {400, 300, 50, 0};
    QCOMPARE(f.database.savePaletteData(changed), SaveResult::Updated);
    QCOMPARE(list->count(), 1);
    QVERIFY(list->currentItem());
    QVERIFY(preview->grab().toImage() != before);

    // An active package size filter is answered again when the stored plans change.
    filterLength->setText(QStringLiteral("200"));
    QVERIFY(list->item(0)->isHidden());
    QCOMPARE(f.database.savePaletteData(testhelpers::makeSamplePaletteData(QStringLiteral("other.rob"))),
             SaveResult::Inserted);
    QCOMPARE(list->count(), 2);
    for (int i = 0; i < list->count(); ++i) {
        const bool isOther = list->item(i)->text().startsWith(QStringLiteral("other"));
        QCOMPARE(list->item(i)->isHidden(), !isOther);
    }
}

void MainWindowIntegrationTest::navigationSwitchesPagesAndLocksRobotUntilPlanLoaded()
{
    UiFixture f;
    QVERIFY(f.start());

    auto* betrieb = f.find<QPushButton>("navBetrieb");
    auto* plaene = f.find<QPushButton>("navPlaene");
    auto* roboter = f.find<QPushButton>("navRoboter");
    auto* parameterButton = f.find<QPushButton>("ButtonOpenParameterRoboter");
    QVERIFY(betrieb && plaene && roboter && parameterButton);

    QCOMPARE(f.currentPage(), QStringLiteral("MainMenu"));
    QVERIFY(betrieb->isChecked());

    // Robot parameters stay locked without a plan, tab and button alike.
    QVERIFY(!roboter->isEnabled());
    QVERIFY(!parameterButton->isEnabled());
    roboter->click();
    QCOMPARE(f.currentPage(), QStringLiteral("MainMenu"));

    f.loadSamplePlan();
    QTRY_VERIFY(roboter->isEnabled());
    QVERIFY(parameterButton->isEnabled());

    QTest::mouseClick(roboter, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("RoboParameter"));
    QVERIFY(roboter->isChecked());
    QVERIFY(!betrieb->isChecked());

    // Tapping the active tab again keeps it active.
    QTest::mouseClick(roboter, Qt::LeftButton);
    QVERIFY(roboter->isChecked());
    QCOMPARE(f.currentPage(), QStringLiteral("RoboParameter"));

    QTest::mouseClick(plaene, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("PlanLibrary"));
    QVERIFY(plaene->isChecked());
    QVERIFY(!roboter->isChecked());

    QTest::mouseClick(betrieb, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("MainMenu"));
    QTest::mouseClick(parameterButton, Qt::LeftButton);
    QCOMPARE(f.currentPage(), QStringLiteral("RoboParameter"));
    QVERIFY(roboter->isChecked());
}

void MainWindowIntegrationTest::qrCodeTabIsHiddenWithoutPlanner()
{
    UiFixture f;
    QVERIFY(f.start());

    // No planner configured: no QR tab, nothing to scan, no planner notices.
    auto* qrTab = f.find<QPushButton>("navQrCode");
    auto* qrCode = f.find<QWidget>("plannerQrCode");
    QVERIFY(qrTab && qrCode);
    QVERIFY(!qrTab->isVisible());
    QVERIFY(!qrCode->isVisible());
    QVERIFY(!f.find<QPushButton>("plannerNewVersionNotice")->isVisible());
    QVERIFY(!f.find<QWidget>("navPlaeneBadge")->isVisible());

    // "Betrieb" is the operating form, the scanner image and the two actions.
    QWidget* mainPage = f.find<QWidget>("MainMenu");
    QVERIFY(!mainPage->isAncestorOf(f.find<QWidget>("plannerFinalsList")));
    for (const char* name : {"EingabePallettenplan", "label_7", "ButtonOpenParameterRoboter", "ButtonDatenSenden"}) {
        QVERIFY2(mainPage->isAncestorOf(f.find<QWidget>(name)), name);
        QVERIFY2(f.find<QWidget>(name)->isVisible(), name);
    }

    // The QR code is not part of the operating page.
    QVERIFY(!f.find<QWidget>("MainMenu")->isAncestorOf(qrCode));
    QVERIFY(f.find<QWidget>("QrCodePage")->isAncestorOf(qrCode));
}

void MainWindowIntegrationTest::operatorTextsAvoidPlannerJargon()
{
    UiFixture f;
    QVERIFY(f.start());

    // Operators do not know the planner's word "Fertigstand": planner plans are
    // plans in "Pläne".
    QVERIFY(f.find<QPushButton>("plannerNewVersionNotice")->text().contains(QStringLiteral("im Tab Pläne")));
    for (QLabel* label : f.window->findChildren<QLabel*>()) {
        QVERIFY2(!label->text().contains(QStringLiteral("Fertigst"), Qt::CaseInsensitive),
                 qPrintable(label->objectName() + ": " + label->text()));
    }
    for (QAbstractButton* button : f.window->findChildren<QAbstractButton*>()) {
        QVERIFY2(!button->text().contains(QStringLiteral("Fertigst"), Qt::CaseInsensitive),
                 qPrintable(button->objectName() + ": " + button->text()));
    }
}

void MainWindowIntegrationTest::ur20NoticeBarOffersPaletteRelease()
{
    GlobalState& state = GlobalState::instance();
    state.setUr20Palette1Empty(true);
    state.setUr20Palette2Empty(true);
    state.setPalette1NonEmptyTimestamp(0);
    state.setPalette2NonEmptyTimestamp(0);

    UiFixture f;
    QVERIFY(f.start(QStringLiteral("UR20")));

    // A UR20 asks for the palette state at startup; confirm the defaults.
    const auto startupConfirmed = answerNextModalDialog(QStringLiteral("Bestätigen"));
    QTRY_VERIFY(*startupConfirmed);
    QTRY_VERIFY(QApplication::activeModalWidget() == nullptr);

    auto* bar = f.find<QWidget>("noticeBar");
    auto* release1 = f.find<QPushButton>("palette1ClearButton");
    auto* release2 = f.find<QPushButton>("palette2ClearButton");
    QVERIFY(bar && release1 && release2);
    QVERIFY(!bar->isVisible());

    // Palette 1 has been full for longer than the waiting time.
    state.setPalette1NonEmptyTimestamp(QDateTime::currentMSecsSinceEpoch() - 11000);
    state.setUr20Palette1Empty(false);
    QTRY_VERIFY(bar->isVisible());
    QVERIFY(release1->isVisible());
    QVERIFY(!release2->isVisible());

    // The bar stays on every page.
    QTest::mouseClick(f.find<QPushButton>("navPlaene"), Qt::LeftButton);
    QVERIFY(bar->isVisible());

    // Releasing needs a confirmation: "Nein" keeps the palette blocked.
    const auto declined = answerNextModalDialog(QStringLiteral("Nein"));
    QTest::mouseClick(release1, Qt::LeftButton);
    QVERIFY(*declined);
    QVERIFY(!state.ur20Palette1Empty());
    QVERIFY(bar->isVisible());

    const auto confirmed = answerNextModalDialog(QStringLiteral("Ja"));
    QTest::mouseClick(release1, Qt::LeftButton);
    QVERIFY(*confirmed);
    QVERIFY(state.ur20Palette1Empty());
    QCOMPARE(state.palette1NonEmptyTimestamp(), qint64(0));
    QTRY_VERIFY(!bar->isVisible());

    f.window.reset();
    state.setUr20Palette1Empty(true);
    state.setUr20Palette2Empty(true);
}

void MainWindowIntegrationTest::successfulPaletteLoadClosesSuggestions()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    qputenv("MULTIPACK_DISABLE_ROBOT_STATUS_MONITOR", "1");

    GlobalState::instance().clear();

    DatabaseManager database;
    QVERIFY(database.open(tempDir.filePath("palettes.db")));
    QCOMPARE(database.savePaletteData(testhelpers::makeSamplePaletteData()), SaveResult::Inserted);

    MainWindow window;
    window.setDatabaseManager(&database);
    window.setGlobalState(&GlobalState::instance());
    window.show();

    auto* paletteInput = window.findChild<QLineEdit*>("EingabePallettenplan");
    auto* loadButton = window.findChild<QPushButton*>("LadePallettenplan");
    auto* popup = window.findChild<QListView*>("PalettePlanCompletionPopup");

    QVERIFY(paletteInput != nullptr);
    QVERIFY(loadButton != nullptr);
    QVERIFY(popup != nullptr);

    paletteInput->setFocus();
    QTRY_VERIFY(paletteInput->hasFocus());
    paletteInput->setText("sample");
    QTRY_VERIFY(popup->isVisible());

    QTest::mouseClick(loadButton, Qt::LeftButton);
    QTRY_VERIFY(!popup->isVisible());
    QCOMPARE(database.savePaletteData(testhelpers::makeSamplePaletteData("sample2.rob")), SaveResult::Inserted);
    QCoreApplication::processEvents();
    QVERIFY(!popup->isVisible());
    paletteInput->setFocus();
    QTRY_VERIFY(paletteInput->hasFocus());
    paletteInput->setText("sam");
    QTRY_VERIFY(popup->isVisible());
    QCOMPARE(popup->model()->rowCount(), 2);
}

void MainWindowIntegrationTest::failedPaletteLoadKeepsSuggestionsVisible()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    qputenv("MULTIPACK_DISABLE_ROBOT_STATUS_MONITOR", "1");

    DatabaseManager database;
    QVERIFY(database.open(tempDir.filePath("palettes.db")));
    QCOMPARE(database.savePaletteData(testhelpers::makeSamplePaletteData()), SaveResult::Inserted);

    MainWindow window;
    window.setDatabaseManager(&database);
    window.show();

    auto* paletteInput = window.findChild<QLineEdit*>("EingabePallettenplan");
    auto* loadButton = window.findChild<QPushButton*>("LadePallettenplan");
    auto* popup = window.findChild<QListView*>("PalettePlanCompletionPopup");

    QVERIFY(paletteInput != nullptr);
    QVERIFY(loadButton != nullptr);
    QVERIFY(popup != nullptr);

    paletteInput->setFocus();
    QTRY_VERIFY(paletteInput->hasFocus());
    paletteInput->setText("sam");
    QTRY_VERIFY(popup->isVisible());

    // Simulate the plan disappearing/failing to load after suggestions were
    // already presented. Block the database change signal so the popup model
    // remains unchanged and we specifically exercise the failed-load UI path.
    {
        const QSignalBlocker blocker(&database);
        QVERIFY(database.deletePalette("sample.rob"));
    }

    QTest::mouseClick(loadButton, Qt::LeftButton);
    QTRY_VERIFY(popup->isVisible());
}

void MainWindowIntegrationTest::selectedStartLayerReachesRpcAfterRobotStart()
{
    QTemporaryDir tempDir;
    qputenv("MULTIPACK_DISABLE_ROBOT_STATUS_MONITOR", "1");
    auto& state = GlobalState::instance();
    state.clear();
    DatabaseManager database;
    QVERIFY(database.open(tempDir.filePath("palettes.db")));
    auto palette = testhelpers::makeSamplePaletteData();
    palette.metadata.anzLagen = 2;
    palette.layerAssignments = {1, 1};
    palette.intermediaryLayers = {0, 0};
    QCOMPARE(database.savePaletteData(palette), SaveResult::Inserted);
    MainWindow window;
    window.setDatabaseManager(&database);
    window.setGlobalState(&state);
    auto* input = window.findChild<QLineEdit*>("EingabePallettenplan");
    auto* load = window.findChild<QPushButton*>("LadePallettenplan");
    auto* startLayer = window.findChild<QSpinBox*>("EingabeStartlage");
    QVERIFY(input && load && startLayer);
    const QStringList labels = {"label_Startlage", "label_Kartonhoehe", "label_Kartonhoehe_mm",
                                "label_Gewicht", "label_Gewicht_kg"};
    for (const auto& name : labels) {
        auto* label = window.findChild<QLabel*>(name);
        QVERIFY(label);
        QVERIFY(!label->isEnabled());
    }
    input->setText("sample");
    load->click();
    for (const auto& name : labels) QVERIFY(window.findChild<QLabel*>(name)->isEnabled());
    startLayer->setValue(2);
    QCOMPARE(state.startLayer(), 2);
    // Reproduce a stale state write after valueChanged. The robot-start slot must
    // commit the visible value again even without an available physical robot.
    state.setStartLayer(1);
    QVERIFY(QMetaObject::invokeMethod(&window, "onRobotStartClicked", Qt::DirectConnection));
    QCOMPARE(state.startLayer(), 2);
    XmlRpcServer server;
    server.setGlobalState(&state);
    server.setDatabaseManager(&database);
    server.registerStandardMethods();
    QVERIFY(server.start(0));
    window.setXmlRpcServer(&server);
    auto expectRpc = [&](const QByteArray& method, const QByteArray& expected, const QByteArray& params = {}) {
        QTcpSocket socket;
        socket.connectToHost(QHostAddress::LocalHost, server.port());
        QVERIFY(socket.waitForConnected(1000));
        const QByteArray body = "<methodCall><methodName>" + method + "</methodName>" + params + "</methodCall>";
        socket.write("POST /RPC2 HTTP/1.1\r\nHost: localhost\r\nContent-Length: "
                     + QByteArray::number(body.size()) + "\r\n\r\n" + body);
        QTRY_VERIFY_WITH_TIMEOUT(socket.bytesAvailable() > 0, 3000);
        const auto reply = socket.readAll();
        QVERIFY2(reply.contains(expected), reply.constData());
    };
    expectRpc("UR_Startlage", "<int>2</int>");
    expectRpc("UR_SetFileName", "SAMPLE.rob",
              "<params><param><value><string>SAMPLE</string></value></param></params>");
    QCOMPARE(state.currentFileName(), QString("sample.rob"));
    expectRpc("UR_GetStatus", "<boolean>0</boolean>");
    expectRpc("UR_Startlage", "<int>503</int>");
    expectRpc("UR_ReadDataFromUsbStick", "<int>0</int>");
    expectRpc("UR_Startlage", "<int>2</int>");
    QCOMPARE(state.currentLayer(), 2);
    QCOMPARE(database.savePaletteData(testhelpers::makeSamplePaletteData("sample.rob", palette.metadata.fileTimestamp + 1)), SaveResult::Updated);
    expectRpc("UR_ReadDataFromUsbStick", "<int>0</int>");
    QCOMPARE(startLayer->maximum(), 1);
    QCOMPARE(startLayer->value(), 1);
    QVERIFY(QMetaObject::invokeMethod(&window, "onRobotStartClicked", Qt::DirectConnection));
    expectRpc("UR_Startlage", "<int>1</int>");

    auto other = testhelpers::makeSamplePaletteData("other.rob");
    other.packageDimensions.height = 111;
    QCOMPARE(database.savePaletteData(other), SaveResult::Inserted);
    expectRpc("UR_SetFileName", "other.rob",
              "<params><param><value><string>other</string></value></param></params>");
    auto* edits = window.findChild<multipack::ui::DimensionInputHandler*>();
    QVERIFY(edits);
    edits->setDebounceDelay(30000);
    window.findChild<QLineEdit*>("EingabeKartonhoehe")->setText("222");
    QVERIFY(edits->hasPendingChanges());
    bool dismissed = false;
    QTimer::singleShot(0, &window, [&]() {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        QVERIFY(box);
        expectRpc("UR_ReadDataFromUsbStick", "<int>0</int>");
        dismissed = !box->isVisible();
        if (!dismissed) box->reject();
    });
    QVERIFY(QMetaObject::invokeMethod(edits, "onDebounceTimeout", Qt::DirectConnection));
    QVERIFY(dismissed);
    QVERIFY(!edits->hasPendingChanges());
    QCOMPARE(database.loadPaletteData("other.rob")->packageDimensions.height, 111);
    QVERIFY(window.findChild<QLabel*>("LabelPalletenplanInfo")->text().contains("other"));
    QCOMPARE(window.findChild<QLineEdit*>("EingabeKartonhoehe")->text(), QString("111"));
    QCOMPARE(input->text(), QString("other"));
    window.findChild<QLineEdit*>("EingabeKartonGewicht")->setText("2.50");
    QVERIFY(edits->hasPendingChanges());
    expectRpc("UR_SetFileName", "missing.rob",
              "<params><param><value><string>missing</string></value></param></params>");
    expectRpc("UR_ReadDataFromUsbStick", "<int>1</int>");
    QVERIFY(!edits->hasPendingChanges());
    QVERIFY(!startLayer->isEnabled());
    QVERIFY(window.findChild<QLabel*>("LabelPalletenplanInfo")->text().contains("Kein Plan"));
    window.setXmlRpcServer(nullptr);
}

void MainWindowIntegrationTest::immutableUpdateRetryAndOperatorMessages()
{
    using namespace multipack::system;
    QTemporaryDir dir;
    QLocalServer server;
    QVERIFY(server.listen(dir.filePath("control.sock")));
    qputenv("MULTIPACK_IMMUTABLE", "1");
    AutoUpdater updater(nullptr, server.fullServerName());
    MainWindow window;
    window.setAutoUpdater(&updater);
    auto* client = updater.findChild<SystemUpdaterClient*>();
    QSignalSpy failures(&updater, &AutoUpdater::updateFailed);
    QSignalSpy progress(&updater, &AutoUpdater::downloadProgress);
    QTRY_VERIFY(server.hasPendingConnections());
    auto* heldStatus = server.nextPendingConnection();
    QTRY_VERIFY(heldStatus->canReadLine()); heldStatus->readLine();
    QTimer acceptDialog;
    acceptDialog.setInterval(10);
    connect(&acceptDialog, &QTimer::timeout, &window, [] {
        for (auto* widget : QApplication::topLevelWidgets()) {
            if (auto* dialog = qobject_cast<QInputDialog*>(widget)) {
                dialog->setTextValue("rpi-hmi-v2");
                dialog->accept();
            }
        }
    });
    acceptDialog.start();
    updater.installSystemVersion("rpi-hmi-v2"); // User confirms while background status is pending.
    QCOMPARE(failures.count(), 1);
    QVERIFY(failures.first().first().toString().contains("retry", Qt::CaseInsensitive));
    auto* feedback = window.findChild<QLabel*>("updateStatusLabel");
    QVERIFY(feedback && feedback->text().contains("retry", Qt::CaseInsensitive));
    QSignalSpy checked(&updater, &AutoUpdater::checkCompleted);
    QVERIFY(updater.checkForUpdates()); // Join the background status request.
    acceptDialog.stop();
    QTimer rejectDialog;
    connect(&rejectDialog, &QTimer::timeout, &window, [] {
        if (auto* dialog = qobject_cast<QInputDialog*>(QApplication::activeModalWidget()))
            dialog->reject();
    });
    rejectDialog.start(10);
    heldStatus->write("{\"phase\":\"idle\",\"boot\":{}}\n"); heldStatus->flush();
    QTRY_VERIFY(!client->busy());
    rejectDialog.stop();
    QCOMPARE(checked.count(), 1);
    acceptDialog.start();
    auto& messages = multipack::message::StatusManager::instance();
    messages.showError("Operator warning", 10000);
    client->response(QJsonObject{{"phase", "idle"}, {"boot", QJsonObject{}}});
    QCOMPARE(messages.currentMessage(), QString("Operator warning"));
    QCOMPARE(progress.count(), 0);
    int installs = 0;
    connect(&server, &QLocalServer::newConnection, &server, [&] {
        auto* peer = server.nextPendingConnection();
        connect(peer, &QLocalSocket::readyRead, peer, [&, peer] {
            if (!peer->canReadLine()) return;
            const auto request = QJsonDocument::fromJson(peer->readLine()).object();
            if (request.value("op") == "install") {
                QCOMPARE(request.value("version").toString(), QString("rpi-hmi-v2"));
                ++installs;
                peer->write("{\"accepted\":true}\n");
            } else {
                peer->write("{\"phase\":\"error\",\"error\":\"download failed\",\"boot\":{}}\n");
            }
            peer->flush();
        });
    });
    QVERIFY(updater.checkForUpdates()); // Saved failure must still open the VERSION dialog.
    QTRY_COMPARE(installs, 1);
    QTRY_COMPARE(updater.currentStatus(), UpdateStatus::Downloading);
    QVERIFY(progress.count() > 0); // Real update progress is still visible.
    client->response(QJsonObject{{"phase", "downloading"}, {"bytes", 1}, {"total", 4}});
    QVERIFY(feedback->text().contains("25 %"));
    acceptDialog.stop();
    client->response(QJsonObject{{"phase", "error"}, {"error", "new download failed"}});
    QCOMPARE(failures.count(), 2);
    client->response(QJsonObject{{"phase", "error"}, {"error", "new download failed"}});
    QCOMPARE(failures.count(), 2); // Repeated background failure status stays quiet.
    qunsetenv("MULTIPACK_IMMUTABLE");
}

int main(int argc, char** argv)
{
#ifdef Q_OS_WIN
    qputenv("QT_QPA_PLATFORM", "windows");
#else
    qputenv("QT_QPA_PLATFORM", "offscreen");
#endif
    qputenv("QT_PLUGIN_PATH", QDir::toNativeSeparators(QLibraryInfo::path(QLibraryInfo::PluginsPath)).toUtf8());

    QApplication app(argc, argv);
    MainWindowIntegrationTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_mainwindow_integration.moc"
