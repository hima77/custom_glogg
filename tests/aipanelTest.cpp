#include "gmock/gmock.h"

#include <QtGlobal>

// (the AI tool is replaced by a shell script)
#ifdef Q_OS_UNIX

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFile>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QToolButton>
#include <QTreeWidget>

#include "aipanel.h"
#include "analysisview.h"
#include "data/logdata.h"
#include "test_utils.h"

using namespace testing;

namespace {
// Finds three occurrences, then describes the first line of the one it is given.
// Each request is written in the file 'requests'.
const char* const FAKE_CLAUDE = R"SH(#!/bin/sh
cd "$(dirname "$0")"
if [ "$1" = --version ]; then echo "1.0 (fake)"; exit 0; fi
cat > prompt
if grep -q "suggest the keywords" prompt; then
    echo keywords >> requests
    echo '{"keywords": [{"comment": "a", "pattern": "event 1000\\\\d+"},
        {"comment": "b", "pattern": "nothing"}]}'
elif grep -q "A tool has found this problem" prompt; then
    echo fault >> requests
    echo "the explanation"
elif grep -q "find every occurrence" prompt; then
    echo search >> requests
    echo '{"occurrences": [
        {"start_line": 1, "end_line": 2, "title": "first", "summary": "a"},
        {"start_line": 3, "end_line": 4, "title": "second", "summary": "b"},
        {"start_line": 5, "end_line": 6, "title": "third", "summary": "c"}]}'
else
    line=$(sed -n 's/^L\([0-9]*\)|.*/\1/p' prompt | head -1)
    echo "analysis $line" >> requests
    [ -e "fail$line" ] && exit 1
    echo "{\"summary\": \"summary of $line\", \"steps\": [{\"lines\": [$line],
        \"lane\": \"device_manager\", \"event\": \"e\", \"label\": \"l\"}]}"
fi
)SH";
}

class AiPanelTest : public Test {
  public:
    void SetUp() override
    {
        write( "claude", FAKE_CLAUDE );
        QFile::setPermissions( directory.filePath( "claude" ),
                QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner );
        path = qgetenv( "PATH" );
        qputenv( "PATH", directory.path().toLocal8Bit() + ":" + path );

        QString content;
        for ( const char* time : { "10:00:01", "10:00:02", "10:10:01", "10:10:02",
                "10:20:01", "10:20:02" } )
            content += QString( "12-26 %1.000  1000  2436  4060 V UsbDeviceManager: event %2\n" )
                .arg( time ).arg( QString( time ).remove( ':' ) );
        write( "log.txt", content.toUtf8() );
        log = std::make_shared<LogData>();
        SafeQSignalSpy spy( log.get(), SIGNAL( loadingFinished( LoadingStatus ) ) );
        log->attachFile( directory.filePath( "log.txt" ) );
        ASSERT_TRUE( spy.safeWait() );

        panel.reset( new AiPanel( []() { return QString(); },
                    [this]() { return directory.filePath( "log.txt" ); },
                    [this]() { return log; },
                    []() { return AiPanel::Results(); },
                    []( AiCli::Context ) { return AiPanel::Lines(); } ) );
        panel->show();
        ASSERT_TRUE( waitUntil( [this]() { return button( "aiRun" )->isEnabled(); } ) );
        auto task = panel->findChild<QComboBox*>( "aiTask" );
        task->setCurrentIndex( task->findText( "Scenario analysis (USB)" ) );
        panel->findChild<QPlainTextEdit*>( "aiPrompt" )->setPlainText( "scenario" );
    }

    void TearDown() override { qputenv( "PATH", path ); }

    void write( const QString& name, const QByteArray& content )
    {
        QFile file( directory.filePath( name ) );
        file.open( QIODevice::WriteOnly );
        file.write( content );
    }

    // What has been asked to the AI since the last call
    QStringList requests()
    {
        QFile file( directory.filePath( "requests" ) );
        file.open( QIODevice::ReadOnly );
        const QStringList all = QString( file.readAll() ).split( '\n', QString::SkipEmptyParts );
        const QStringList result = all.mid( nbRequests );
        nbRequests = all.size();
        return result;
    }

    template <typename Condition> bool waitUntil( Condition condition )
    { return QTest::qWaitFor( condition, 10000 ); }

    QToolButton* button( const char* name ) { return panel->findChild<QToolButton*>( name ); }

    // The new dialog
    QTreeWidget* openedList()
    {
        waitUntil( [this]() { return dialog() != nullptr; } );
        return dialog() ? dialog()->findChild<QTreeWidget*>() : nullptr;
    }
    QDialog* dialog()
    {
        for ( QDialog* dialog : panel->findChildren<QDialog*>( "aiOccurrences" ) )
            if ( dialog->isVisible() )
                return dialog;
        return nullptr;
    }
    QPushButton* okButton()
    { return dialog()->findChild<QDialogButtonBox*>()->button( QDialogButtonBox::Ok ); }

    // As the user does, only with the mouse
    void click( QTreeWidget* list, int row, Qt::KeyboardModifiers modifiers = Qt::NoModifier )
    {
        QTest::mouseClick( list->viewport(), Qt::LeftButton, modifiers,
                list->visualItemRect( list->topLevelItem( row ) ).center() );
    }

    bool waitForEnd()
    { return waitUntil( [this]() { return button( "aiRun" )->isEnabled(); } ); }

    // Titles in the window opened by a button
    QStringList displayed( const char* button_name )
    {
        button( button_name )->click();
        AnalysisWindow* window = panel->findChildren<AnalysisWindow*>().last();
        QStringList titles;
        if ( auto box = window->findChild<QComboBox*>( "analysisBox" ) )
            for ( int i = 0; i < box->count(); ++i ) {
                box->setCurrentIndex( i );
                titles << box->itemText( i ).section( ' ', -1 );
            }
        else
            titles << "one";
        delete window;
        return titles;
    }

    QTemporaryDir directory;
    QByteArray path;
    int nbRequests = 0;
    std::shared_ptr<LogData> log;
    std::unique_ptr<AiPanel> panel;
};

TEST_F( AiPanelTest, SeveralSequencesAreAnalysedAndKept ) {
    ASSERT_FALSE( button( "aiSequences" )->isEnabled() );
    button( "aiRun" )->click();
    QTreeWidget* list = openedList();
    ASSERT_TRUE( list );
    // The most recent one is proposed
    ASSERT_TRUE( list->topLevelItem( 2 )->isSelected() );
    click( list, 0 );
    click( list, 2, Qt::ControlModifier );
    ASSERT_THAT( list->selectedItems().size(), Eq( 2 ) );
    ASSERT_THAT( okButton()->text(), Eq( "Analyse" ) );
    okButton()->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "search", "analysis 1", "analysis 5" } ) );
    ASSERT_THAT( displayed( "aiDiagram" ), Eq( QStringList{ "first", "third" } ) );
    ASSERT_THAT( displayed( "aiSteps" ), Eq( QStringList{ "first", "third" } ) );

    // The dialog is opened again without the AI, which is only used for the new one
    button( "aiSequences" )->click();
    list = openedList();
    ASSERT_THAT( list->selectedItems().size(), Eq( 2 ) );
    ASSERT_THAT( list->topLevelItem( 0 )->text( 2 ), Eq( "Yes" ) );
    ASSERT_THAT( list->topLevelItem( 1 )->text( 2 ), Eq( "" ) );
    ASSERT_THAT( okButton()->text(), Eq( "Show" ) );
    click( list, 1, Qt::ControlModifier );
    okButton()->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "analysis 3" } ) );
    ASSERT_THAT( displayed( "aiSteps" ), Eq( QStringList{ "first", "second", "third" } ) );

    // Those already analysed are displayed at once
    button( "aiSequences" )->click();
    list = openedList();
    click( list, 1 );
    okButton()->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList() ) );
    ASSERT_THAT( panel->findChildren<AnalysisWindow*>().size(), Eq( 1 ) );
    ASSERT_THAT( displayed( "aiSteps" ), Eq( QStringList{ "one" } ) );
}

TEST_F( AiPanelTest, SameScenarioIsNotSearchedAgain ) {
    button( "aiRun" )->click();
    ASSERT_TRUE( openedList() );
    dialog()->reject();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "search" } ) );

    // The dialog can be cancelled and opened again
    for ( int i = 0; i < 2; ++i ) {
        button( "aiRun" )->click();
        ASSERT_TRUE( openedList() );
        dialog()->reject();
        ASSERT_TRUE( waitForEnd() );
    }
    ASSERT_THAT( requests(), Eq( QStringList() ) );

    // Unless the user asks for it, or changes something
    button( "aiRun" )->click();
    openedList();
    dialog()->findChild<QPushButton*>( "aiSearchAgain" )->click();
    ASSERT_TRUE( waitUntil( [this]() { return dialog() != nullptr; } ) );
    dialog()->reject();
    ASSERT_THAT( requests(), Eq( QStringList{ "search" } ) );
    panel->findChild<QPlainTextEdit*>( "aiPrompt" )->setPlainText( "other" );
    button( "aiRun" )->click();
    ASSERT_TRUE( openedList() );
    dialog()->reject();
    ASSERT_THAT( requests(), Eq( QStringList{ "search" } ) );
}

TEST_F( AiPanelTest, ScenariosOfTheModuleAreRecommended ) {
    auto topics = panel->findChild<QComboBox*>( "aiTopic" );
    auto scenarios = panel->findChild<QComboBox*>( "aiScenario" );
    auto task = panel->findChild<QComboBox*>( "aiTask" );
    auto prompt = panel->findChild<QPlainTextEdit*>( "aiPrompt" );
    const QString usb = QString::fromUtf8( "잠금해제 후 단말에 USB 이어폰 연결" );
    const QString charging = QString::fromUtf8( "유선 충전 시작" );
    const auto choose = [scenarios]( const QString& name ) {
        const int index = scenarios->findText( name );
        scenarios->setCurrentIndex( index );
        QMetaObject::invokeMethod( scenarios, "activated", Q_ARG( int, index ) );
    };

    // USB is the default one
    ASSERT_THAT( topics->currentText(), Eq( "USB" ) );
    ASSERT_THAT( scenarios->findText( charging ), Eq( -1 ) );
    task->setCurrentIndex( 0 );
    choose( usb );
    ASSERT_THAT( task->currentText(), Eq( "Scenario analysis (USB)" ) );

    topics->setCurrentIndex( topics->findText( "Battery" ) );
    ASSERT_THAT( scenarios->findText( usb ), Eq( -1 ) );
    // (what the user was doing is kept)
    ASSERT_TRUE( prompt->toPlainText().contains( QString::fromUtf8( "이어폰" ) ) );

    // Only USB can be analysed as a scenario
    choose( charging );
    ASSERT_THAT( task->currentText(), Eq( "Prompt" ) );
    const QString question = prompt->toPlainText();
    ASSERT_TRUE( question.contains( "Battery" ) );
    button( "aiRun" )->click();
    ASSERT_THAT( panel->findChild<QLabel*>( "aiStatus" )->text(),
            Eq( "Choose the log to use in Input first" ) );
    ASSERT_THAT( requests(), Eq( QStringList() ) );
    // The keywords are about events
    const QString charger = QString::fromUtf8( "충전기 연결" );
    task->setCurrentIndex( 3 );
    ASSERT_THAT( prompt->toPlainText(), Eq( "" ) );
    ASSERT_THAT( scenarios->findText( charging ), Eq( -1 ) );
    choose( charger );
    ASSERT_THAT( task->currentIndex(), Eq( 3 ) );
    ASSERT_THAT( prompt->toPlainText(), Eq( scenarios->currentData().toString() ) );
    task->setCurrentIndex( 0 );
    ASSERT_THAT( prompt->toPlainText(), Eq( "" ) );
    choose( charging );
    ASSERT_THAT( prompt->toPlainText(), Eq( question ) );

    topics->setCurrentIndex( topics->findText( "All" ) );
    ASSERT_THAT( scenarios->currentText(), Eq( charging ) );
    ASSERT_THAT( scenarios->findText( usb ), Ne( -1 ) );
}

TEST_F( AiPanelTest, LinesOfTheSuggestedKeywordsAreCounted ) {
    QList<Keyword> suggested;
    QObject::connect( panel.get(), &AiPanel::keywordsSuggested,
            [&suggested]( const QList<Keyword>& keywords ) { suggested = keywords; } );
    auto input = panel->findChild<QComboBox*>( "aiInput" );
    auto result = panel->findChild<QPlainTextEdit*>( "aiResult" );
    panel->findChild<QComboBox*>( "aiTask" )->setCurrentIndex( 3 );

    // What the user has written is kept
    input->setCurrentIndex( input->findText( "Main window (whole log)" ) );
    button( "aiRun" )->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "keywords" } ) );
    ASSERT_THAT( suggested.size(), Eq( 2 ) );
    ASSERT_THAT( suggested[0].comment, Eq( "[AI] a" ) );
    const QString text = result->toPlainText();
    ASSERT_TRUE( text.contains( "2 lines  [AI] a<>event 1000\\d+" ) ) << text.toStdString();
    ASSERT_TRUE( text.contains( "0 lines (not in the log)  [AI] b<>nothing" ) );

    // There is nothing to count without a log
    result->clear();
    input->setCurrentIndex( input->findText( "No log" ) );
    button( "aiRun" )->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_TRUE( result->toPlainText().contains( "\n[AI] a<>event" ) );
}

TEST_F( AiPanelTest, FaultsAreFoundWithoutAiAndExplainedOnRequest ) {
    auto result = panel->findChild<QPlainTextEdit*>( "aiResult" );
    button( "aiFaults" )->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_TRUE( result->toPlainText().contains( "No crash, ANR, watchdog, kernel panic, deadlock or low memory found" ) );
    ASSERT_TRUE( panel->findChildren<FaultWindow*>().isEmpty() );

    write( "log.txt", "[   10.000000] usb: ready\n"
            "[   11.000000] Unable to handle kernel NULL pointer dereference at virtual address 0000000000000010\n"
            "[   11.000001] pc : dwc3_run+0x10/0x20 [dwc3]\n"
            "[   11.000002] Kernel panic - not syncing: Oops: Fatal exception\n"
            "[   20.000000] INFO: task a:1 blocked for more than 120 seconds.\n" );
    log = std::make_shared<LogData>();
    SafeQSignalSpy spy( log.get(), SIGNAL( loadingFinished( LoadingStatus ) ) );
    log->attachFile( directory.filePath( "log.txt" ) );
    ASSERT_TRUE( spy.safeWait() );

    button( "aiFaults" )->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( panel->findChildren<FaultWindow*>().size(), Eq( 1 ) );
    FaultWindow* window = panel->findChildren<FaultWindow*>().first();
    auto list = window->findChild<QTreeWidget*>( "faultList" );
    ASSERT_THAT( list->topLevelItemCount(), Eq( 2 ) );
    ASSERT_THAT( list->topLevelItem( 0 )->text( 6 ), Eq( QString( "dwc3" ) ) );
    // Nothing is sent before the user asks for it
    ASSERT_TRUE( requests().isEmpty() );

    QList<LogSection> sections;
    QObject::connect( panel.get(), &AiPanel::sectionsRequested,
            [&sections]( const QList<LogSection>& added, bool ) { sections = added; } );
    window->findChild<QPushButton*>( "faultAdd" )->click();
    ASSERT_THAT( sections.size(), Eq( 1 ) );
    ASSERT_THAT( sections[0].cycles, Eq( QList<QList<qint64>>{ { 1, 2, 3 } } ) );

    window->findChild<QPushButton*>( "faultExplain" )->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "fault" } ) );
    ASSERT_TRUE( result->toPlainText().contains( "the explanation" ) );
    QFile prompt( directory.filePath( "prompt" ) );
    ASSERT_TRUE( prompt.open( QIODevice::ReadOnly ) );
    ASSERT_TRUE( prompt.readAll().contains( "L3 [   11.000001] pc : dwc3_run" ) );
}

TEST_F( AiPanelTest, FinishedSequencesAreKeptAfterAFailure ) {
    write( "fail3", "" );
    button( "aiRun" )->click();
    openedList()->selectAll();
    okButton()->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "search", "analysis 1", "analysis 3" } ) );
    ASSERT_TRUE( panel->findChild<QPlainTextEdit*>( "aiResult" )->toPlainText().contains(
                "[2 of the 3 selected sequences are not analysed]" ) );
    ASSERT_THAT( displayed( "aiSteps" ), Eq( QStringList{ "one" } ) );

    // Only the missing ones are asked again
    QFile::rename( directory.filePath( "fail3" ), directory.filePath( "ok" ) );
    button( "aiSequences" )->click();
    ASSERT_THAT( openedList()->selectedItems().size(), Eq( 3 ) );
    okButton()->click();
    ASSERT_TRUE( waitForEnd() );
    ASSERT_THAT( requests(), Eq( QStringList{ "analysis 3", "analysis 5" } ) );
    ASSERT_THAT( displayed( "aiDiagram" ), Eq( QStringList{ "first", "second", "third" } ) );
}

#endif
