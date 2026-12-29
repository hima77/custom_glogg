/*
 * This file is part of custom_glogg, which is based on glogg.
 *
 * glogg is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * glogg is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with glogg.  If not, see <http://www.gnu.org/licenses/>.
 */


// This file implements AiPanel, the panel running an external AI tool.

#include "aipanel.h"

#include <algorithm>

#include <QComboBox>
#include <QDateTime>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStandardItemModel>
#include <QTextCodec>
#include <QRegularExpression>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

#include "keywordsuggestion.h"
#include "log.h"

#include "analysisreport.h"
#include "analysisview.h"
#include "configuration.h"
#include "persistentinfo.h"
#include "keywordcounter.h"
#include "scenariolist.h"
#include "data/logdata.h"

using AiCli::Context;
using AiCli::Provider;

namespace {
    const int DETECT_TIMEOUT_MS = 15000;
    const int KILL_DELAY_MS = 3000;
    // Data of the list of scenarios
    const int MODULE_ROLE = Qt::UserRole + 1;

    // Last lines of the error output
    QString lastLines( const QString& text, int nb )
    {
        const QStringList lines = text.trimmed().split( '\n' );
        return QStringList( lines.mid( qMax( 0, lines.size() - nb ) ) ).join( '\n' );
    }
}

// List of scenarios, updated each time it is opened
class ScenarioBox : public QComboBox
{
  public:
    explicit ScenarioBox( std::function<void()> reload ) : reload_( reload ) {}

    void showPopup() override
    {
        reload_();
        QComboBox::showPopup();
    }

  private:
    std::function<void()> reload_;
};

//
// AiProcess
//

void AiProcess::setupChildProcess()
{
#ifdef Q_OS_UNIX
    // (executed in the child)
    ::setpgid( 0, 0 );
#endif
}

void AiProcess::requestStop()
{
    if ( processId() <= 0 )
        return;

#ifdef Q_OS_UNIX
    ::kill( -static_cast<pid_t>( processId() ), SIGTERM );
#else
    // (terminate() has no effect on console applications)
    QProcess::execute( "taskkill", { "/T", "/F", "/PID",
            QString::number( processId() ) } );
#endif
}

void AiProcess::forceStop()
{
#ifdef Q_OS_UNIX
    if ( processId() > 0 )
        ::kill( -static_cast<pid_t>( processId() ), SIGKILL );
#endif
    kill();
}

void AiProcess::stopAndWait()
{
    if ( state() == QProcess::NotRunning )
        return;

    requestStop();
    if ( !waitForFinished( 1000 ) ) {
        forceStop();
        waitForFinished( 1000 );
    }
}

//
// AiPanel
//

AiPanel::AiPanel( TextProvider selection, TextProvider log_file,
        LogProvider log, ResultsProvider results, LinesProvider lines,
        QWidget* parent )
    : QWidget( parent ), getSelection_( selection ), getLogFile_( log_file ),
    getLog_( log ), getResults_( results ), getLines_( lines )
{
    providerBox_ = new QComboBox;
    providerBox_->setObjectName( "aiProvider" );
    for ( Provider p : { Provider::ClaudeCode, Provider::Codex } )
        providerBox_->addItem( AiCli::displayName( p ), static_cast<int>( p ) );

    modelBox_ = new QComboBox;
    modelBox_->setObjectName( "aiModel" );
    modelBox_->setEditable( true );
    modelBox_->setInsertPolicy( QComboBox::NoInsert );
    modelBox_->setMinimumContentsLength( 18 );
    modelBox_->setToolTip( tr( "Choose a model or type its name" ) );

    detectButton_ = new QToolButton;
    detectButton_->setObjectName( "aiDetect" );
    detectButton_->setText( tr( "Detect" ) );
    detectButton_->setToolTip( tr( "Look for the tool on this computer" ) );

    statusLabel_ = new QLabel;
    statusLabel_->setObjectName( "aiStatus" );
    // Do not force the width of the window
    statusLabel_->setSizePolicy( QSizePolicy::Ignored, QSizePolicy::Preferred );

    taskBox_ = new QComboBox;
    taskBox_->setObjectName( "aiTask" );
    taskBox_->addItem( tr( "Prompt" ), static_cast<int>( Task::Prompt ) );
    taskBox_->addItem( tr( "Scenario analysis (USB)" ), static_cast<int>( Task::Scenario ) );
    taskBox_->addItem( QString::fromUtf8( "로그에서 시퀀스 역추적" ),
            static_cast<int>( Task::TraceBack ) );
    taskBox_->addItem( QString::fromUtf8( "이벤트에 대한 추천 키워드 생성" ),
            static_cast<int>( Task::Keywords ) );
    taskBox_->setToolTip( tr( "What to ask the AI" ) );

    inputBox_ = new QComboBox;
    inputBox_->setObjectName( "aiInput" );
    inputBox_->addItem( tr( "No log" ), static_cast<int>( Context::None ) );
    inputBox_->addItem( tr( "Selected text" ), static_cast<int>( Context::Selection ) );
    inputBox_->addItem( tr( "Main window (whole log)" ), static_cast<int>( Context::File ) );
    inputBox_->addItem( tr( "Search results" ), static_cast<int>( Context::Results ) );
    inputBox_->setToolTip( tr( "Part of the log to use. It is sent to the AI service." ) );

    runButton_ = new QToolButton;
    runButton_->setObjectName( "aiRun" );
    runButton_->setText( tr( "Run" ) );
    runButton_->setToolTip( tr( "Run the prompt (Ctrl+Enter)" ) );

    stopButton_ = new QToolButton;
    stopButton_->setObjectName( "aiStop" );
    stopButton_->setIcon( QIcon( ":/images/stop14.png" ) );
    stopButton_->setToolTip( tr( "Stop" ) );

    scenarioBox_ = new ScenarioBox( [this]() { loadScenarios(); } );
    scenarioBox_->setObjectName( "aiScenario" );
    scenarioLabel_ = new QLabel;

    sequencesButton_ = new QToolButton;
    sequencesButton_->setObjectName( "aiSequences" );
    sequencesButton_->setText( tr( "Sequences..." ) );
    sequencesButton_->setToolTip( tr( "Choose other sequences found by the last scenario "
                "analysis, without searching them again" ) );
    diagramButton_ = new QToolButton;
    diagramButton_->setObjectName( "aiDiagram" );
    diagramButton_->setText( tr( "Sequence diagram" ) );
    diagramButton_->setToolTip( tr( "Show the diagram of the last sequences analysed" ) );
    stepsButton_ = new QToolButton;
    stepsButton_->setObjectName( "aiSteps" );
    stepsButton_->setText( tr( "Log steps" ) );
    stepsButton_->setToolTip( tr( "Show the log steps of the last sequences analysed" ) );

    repetitionsButton_ = new QToolButton;
    repetitionsButton_->setObjectName( "aiRepetitions" );
    repetitionsButton_->setText( tr( "Repetitions" ) );
    repetitionsButton_->setToolTip( tr( "Look for what is repeated in the lines about this "
                "topic of the input, or of the whole log if there is none (without AI)" ) );
    faultsButton_ = new QToolButton;
    faultsButton_->setObjectName( "aiFaults" );
    faultsButton_->setText( tr( "Faults" ) );
    faultsButton_->setToolTip( tr( "Look for crashes, ANR, watchdogs, kernel panics, "
                "deadlocks and low memory in the whole log, and explain them (without AI)" ) );
    topicBox_ = new ScenarioBox( [this]() { loadTopics(); } );
    topicBox_->setObjectName( "aiTopic" );
    topicBox_->setSizeAdjustPolicy( QComboBox::AdjustToContents );
    topicBox_->setToolTip( tr( "What the repetitions are about, read from %1" )
            .arg( RepetitionTopics::fileName() ) );
    loadTopics();

    promptEdit_ = new QPlainTextEdit;
    promptEdit_->setObjectName( "aiPrompt" );
    promptEdit_->setPlaceholderText( tr( "Prompt (Ctrl+Enter to run)" ) );
    promptEdit_->setTabChangesFocus( true );
    promptEdit_->installEventFilter( this );

    resultView_ = new QPlainTextEdit;
    resultView_->setObjectName( "aiResult" );
    resultView_->setReadOnly( true );
    // Also makes Ctrl+C and Ctrl+A apply to this view
    resultView_->setTextInteractionFlags(
            Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard );
    resultView_->setPlaceholderText( tr( "Result" ) );

    auto toolLayout = new QHBoxLayout;
    toolLayout->setContentsMargins( 6, 0, 6, 0 );
    toolLayout->addWidget( new QLabel( tr( "AI:" ) ) );
    toolLayout->addWidget( providerBox_ );
    toolLayout->addWidget( new QLabel( tr( "Model:" ) ) );
    toolLayout->addWidget( modelBox_ );
    toolLayout->addWidget( detectButton_ );
    toolLayout->addWidget( statusLabel_, 1 );
    toolLayout->addWidget( runButton_ );
    toolLayout->addWidget( stopButton_ );

    auto splitter = new QSplitter( Qt::Horizontal );
    splitter->setChildrenCollapsible( false );

    auto taskLayout = new QHBoxLayout;
    taskLayout->setContentsMargins( 6, 0, 6, 0 );
    taskLayout->addWidget( new QLabel( tr( "Task:" ) ) );
    taskLayout->addWidget( taskBox_ );
    taskLayout->addWidget( new QLabel( tr( "Input:" ) ) );
    taskLayout->addWidget( inputBox_ );
    taskLayout->addWidget( scenarioLabel_ );
    taskLayout->addWidget( scenarioBox_, 1 );
    auto promptLayout = new QVBoxLayout;
    promptLayout->setContentsMargins( 0, 0, 0, 0 );
    promptLayout->addWidget( promptEdit_, 1 );
    auto promptPane = new QWidget;
    promptPane->setLayout( promptLayout );
    splitter->addWidget( promptPane );

    auto buttonLayout = new QHBoxLayout;
    buttonLayout->addWidget( sequencesButton_ );
    buttonLayout->addWidget( diagramButton_ );
    buttonLayout->addWidget( stepsButton_ );
    buttonLayout->addWidget( repetitionsButton_ );
    buttonLayout->addWidget( topicBox_ );
    buttonLayout->addWidget( faultsButton_ );
    buttonLayout->addStretch( 1 );
    auto resultLayout = new QVBoxLayout;
    resultLayout->setContentsMargins( 0, 0, 0, 0 );
    resultLayout->addLayout( buttonLayout );
    resultLayout->addWidget( resultView_, 1 );
    auto resultPane = new QWidget;
    resultPane->setLayout( resultLayout );
    splitter->addWidget( resultPane );
    splitter->setStretchFactor( 0, 2 );
    splitter->setStretchFactor( 1, 3 );

    auto layout = new QVBoxLayout;
    layout->setContentsMargins( 2, 1, 2, 1 );
    layout->addLayout( toolLayout );
    layout->addLayout( taskLayout );
    layout->addWidget( splitter, 1 );
    setLayout( layout );

    applyConfiguration();

    connect( providerBox_, SIGNAL( currentIndexChanged( int ) ),
            this, SLOT( providerChanged() ) );
    connect( modelBox_, SIGNAL( editTextChanged( const QString& ) ),
            this, SLOT( modelChanged() ) );
    connect( detectButton_, SIGNAL( clicked() ), this, SLOT( detect() ) );
    connect( runButton_, SIGNAL( clicked() ), this, SLOT( run() ) );
    connect( stopButton_, SIGNAL( clicked() ), this, SLOT( stop() ) );
    connect( taskBox_, SIGNAL( currentIndexChanged( int ) ),
            this, SLOT( taskChanged() ) );
    connect( inputBox_, SIGNAL( currentIndexChanged( int ) ),
            this, SLOT( inputChanged() ) );
    connect( topicBox_, SIGNAL( currentIndexChanged( int ) ),
            this, SLOT( topicChanged() ) );
    connect( scenarioBox_, SIGNAL( activated( int ) ),
            this, SLOT( scenarioChosen( int ) ) );
    connect( sequencesButton_, SIGNAL( clicked() ), this, SLOT( chooseAgain() ) );
    connect( diagramButton_, SIGNAL( clicked() ), this, SLOT( showDiagram() ) );
    connect( stepsButton_, SIGNAL( clicked() ), this, SLOT( showSteps() ) );
    connect( repetitionsButton_, SIGNAL( clicked() ), this, SLOT( findLogRepetitions() ) );
    connect( faultsButton_, SIGNAL( clicked() ), this, SLOT( findFaults() ) );

    connect( &detectProcess_, SIGNAL( finished( int, QProcess::ExitStatus ) ),
            this, SLOT( detectionFinished() ) );
    connect( &detectProcess_, SIGNAL( errorOccurred( QProcess::ProcessError ) ),
            this, SLOT( detectionFinished() ) );
    detectTimeout_.setSingleShot( true );
    connect( &detectTimeout_, SIGNAL( timeout() ), &detectProcess_, SLOT( kill() ) );

    connect( &runProcess_, SIGNAL( readyReadStandardOutput() ),
            this, SLOT( readOutput() ) );
    connect( &runProcess_, SIGNAL( finished( int, QProcess::ExitStatus ) ),
            this, SLOT( runFinished( int, QProcess::ExitStatus ) ) );
    connect( &runProcess_, SIGNAL( errorOccurred( QProcess::ProcessError ) ),
            this, SLOT( runError( QProcess::ProcessError ) ) );
    connect( &elapsedTimer_, SIGNAL( timeout() ),
            this, SLOT( updateElapsedTime() ) );
}

AiPanel::~AiPanel()
{
    // (this waits for the thread)
    extractor_.reset();
    counter_.reset();
    detectProcess_.disconnect( this );
    runProcess_.disconnect( this );
    detectProcess_.stopAndWait();
    runProcess_.stopAndWait();
}

//
// Configuration
//

Provider AiPanel::provider() const
{
    return static_cast<Provider>( providerBox_->currentData().toInt() );
}

QString AiPanel::model() const
{
    const QString text = modelBox_->currentText().trimmed();
    return text == modelBox_->itemText( 0 ) ? QString() : text;
}

void AiPanel::applyConfiguration()
{
    // The other tabs share the configuration
    if ( phase_ != Phase::Idle )
        return;

    auto config = Persistent<Configuration>( "settings" );
    const int index = qMax( 0, providerBox_->findData( config->aiProvider() ) );
    const bool changed = ( index != providerBox_->currentIndex() );

    {
        QSignalBlocker blocker( providerBox_ );
        providerBox_->setCurrentIndex( index );
    }
    loadModels();

    if ( changed ) {
        detected_ = false;
        if ( isVisible() )
            detect();
    }
    updateState();
}

void AiPanel::loadModels()
{
    const QString model = Persistent<Configuration>( "settings" )
        ->aiModel( providerBox_->currentData().toInt() );

    QSignalBlocker blocker( modelBox_ );
    modelBox_->clear();
    modelBox_->addItem( tr( "Default model" ) );
    modelBox_->addItems( AiCli::suggestedModels( provider() ) );
    if ( model.isEmpty() )
        modelBox_->setCurrentIndex( 0 );
    else
        modelBox_->setEditText( model );
}

void AiPanel::providerChanged()
{
    Persistent<Configuration>( "settings" )
        ->setAiProvider( providerBox_->currentData().toInt() );
    loadModels();
    detect();
}

void AiPanel::modelChanged()
{
    Persistent<Configuration>( "settings" )
        ->setAiModel( providerBox_->currentData().toInt(), model() );
}

//
// Detection
//

void AiPanel::showEvent( QShowEvent* event )
{
    QWidget::showEvent( event );

    if ( !detected_ )
        detect();
}

void AiPanel::detect()
{
    if ( phase_ != Phase::Idle )
        return;

    // Abandon the previous detection
    detectTimeout_.stop();
    if ( detectProcess_.state() != QProcess::NotRunning ) {
        QSignalBlocker blocker( &detectProcess_ );
        detectProcess_.stopAndWait();
    }

    detected_ = true;
    executable_.clear();

    const QString path = AiCli::findExecutable( provider() );
    LOG(logDEBUG) << "AiPanel::detect found: " << path.toStdString();

    if ( path.isEmpty() ) {
        statusLabel_->setText( tr( "'%1' not found" )
                .arg( AiCli::executableName( provider() ) ) );
        statusLabel_->setToolTip( tr( "Install it, then press Detect" ) );
    }
    else {
        statusLabel_->setText( tr( "Detecting..." ) );
        statusLabel_->setToolTip( path );
        detectProcess_.setProcessEnvironment( AiCli::environmentFor( path ) );
        detectProcess_.start( path, { "--version" } );
        detectProcess_.closeWriteChannel();
        detectTimeout_.start( DETECT_TIMEOUT_MS );
    }

    updateState();
}

void AiPanel::detectionFinished()
{
    // (called twice if the process crashed)
    if ( !detectTimeout_.isActive() && detectProcess_.state() != QProcess::NotRunning )
        return;
    detectTimeout_.stop();

    if ( detectProcess_.error() != QProcess::FailedToStart
            && detectProcess_.exitStatus() == QProcess::NormalExit
            && detectProcess_.exitCode() == 0 ) {
        executable_ = statusLabel_->toolTip();
        statusLabel_->setText( tr( "Detected: %1" ).arg( QString::fromUtf8(
                    detectProcess_.readAllStandardOutput() ).trimmed() ) );
    }
    else {
        statusLabel_->setText( tr( "'%1' found but does not work" )
                .arg( AiCli::executableName( provider() ) ) );
    }

    updateState();
}

//
// Running a prompt
//

bool AiPanel::eventFilter( QObject* object, QEvent* event )
{
    if ( object == promptEdit_ && event->type() == QEvent::KeyPress ) {
        auto key_event = static_cast<QKeyEvent*>( event );
        if ( ( key_event->key() == Qt::Key_Return || key_event->key() == Qt::Key_Enter )
                && ( key_event->modifiers() & Qt::ControlModifier ) ) {
            run();
            return true;
        }
    }

    return QWidget::eventFilter( object, event );
}

void AiPanel::run()
{
    const QString user_prompt = promptEdit_->toPlainText().trimmed();

    if ( phase_ != Phase::Idle || executable_.isEmpty() )
        return;

    if ( task() == Task::TraceBack ) {
        startScenario( QString() );
        return;
    }
    if ( user_prompt.isEmpty() ) {
        if ( task() != Task::Prompt )
            statusLabel_->setText( usesEvents() ? tr( "Write or choose an event first" ) :
                    tr( "Write or choose a scenario first" ) );
        return;
    }

    if ( task() == Task::Scenario ) {
        startScenario( user_prompt );
        return;
    }

    Context context = input();
    if ( task() == Task::Prompt && context == Context::None && !isUsbScenario()
            && user_prompt == scenarioPrompt( true ) ) {
        statusLabel_->setText( tr( "Choose the log to use in Input first" ) );
        return;
    }
    QString log_file = getLogFile_();
    QString selection =
        ( context == Context::Selection ) ? getSelection_() : QString();

    if ( context == Context::Selection && selection.isEmpty() ) {
        statusLabel_->setText( tr( "No text is selected in the log" ) );
        return;
    }

    QString description;
    if ( context == Context::Results ) {
        const Results results = getResults_();
        if ( !results.error.isEmpty() ) {
            statusLabel_->setText( results.error );
            return;
        }
        description = " - " + results.description;
        selection = results.text;
        if ( selection.length() > AiCli::MAX_SELECTION_LENGTH ) {
            // Too long for a prompt
            context = Context::ResultsFile;
            QFile file;
            if ( createWorkingDirectory() ) {
                log_file = QDir( workingDirectory_->path() ).filePath( "search_results.txt" );
                file.setFileName( log_file );
            }
            const QByteArray content = selection.toUtf8();
            if ( !file.open( QIODevice::WriteOnly ) || file.write( content ) != content.size()
                    || !file.flush() ) {
                workingDirectory_.reset();
                statusLabel_->setText( tr( "Cannot write the search results" ) );
                return;
            }
        }
    }

    const bool keywords = ( task() == Task::Keywords );
    phase_          = keywords ? Phase::Keywords : Phase::Question;
    stopRequested_  = false;

    if ( !resultView_->document()->isEmpty() )
        appendResult( "\n\n" );
    appendResult( QString( "[%1 - %2 - %3]\n> %4\n\n" )
            .arg( providerBox_->currentText(),
                model().isEmpty() ? modelBox_->itemText( 0 ) : model(),
                ( keywords ? taskBox_->currentText() + " - " : QString() )
                    + inputBox_->currentText() + description,
                QString( user_prompt ).replace( "\n", "\n> " ) ) );

    elapsed_.start();
    elapsedTimer_.start( 1000 );
    updateElapsedTime();
    updateState();

    if ( keywords ) {
        keywordRequest_ = { user_prompt, context, log_file, selection };
        retried_ = false;
        askKeywords();
        return;
    }
    startProcess( AiCli::runArguments( provider(), model(), context, log_file ),
            AiCli::buildPrompt( user_prompt, context, log_file, selection ) );
}

void AiPanel::askKeywords( const QString& previous_error )
{
    const KeywordRequest& request = keywordRequest_;
    answer_.clear();
    startProcess( AiCli::runArguments( provider(), model(), request.context, request.logFile ),
            AiCli::buildPrompt( KeywordSuggestion::prompt( request.event,
                    request.context != Context::None, previous_error ),
                request.context, request.logFile, request.selection ) );
}

void AiPanel::keywordsReceived()
{
    QList<Keyword> keywords;
    int nb_rejected = 0;
    QString error;
    if ( !KeywordSuggestion::parse( answer_, &keywords, &nb_rejected, &error ) ) {
        retry( error );
        return;
    }

    if ( nb_rejected > 0 )
        appendResult( tr( "[%1 keywords ignored: not valid, or matching every line]" )
                .arg( nb_rejected ) + "\n" );
    keywords_ = keywords;

    // Tell which ones are really useful
    QStringList patterns;
    for ( const Keyword& keyword : keywords )
        patterns << keyword.pattern;
    const auto log = getLog_();
    if ( keywordRequest_.context == Context::File && log )
        counter_.reset( new KeywordCounter( patterns, log ) );
    else if ( keywordRequest_.context != Context::None && !keywordRequest_.selection.isEmpty() )
        counter_.reset( new KeywordCounter( patterns, keywordRequest_.selection ) );
    if ( !counter_ ) {
        showKeywords();
        return;
    }

    phase_ = Phase::Counting;
    connect( counter_.get(), &KeywordCounter::progressed, this, [this]( int percent ) {
        if ( phase_ == Phase::Counting )
            statusLabel_->setText( tr( "Counting the lines of the keywords... %1%" ).arg( percent ) );
    } );
    connect( counter_.get(), &QThread::finished, this, [this]() { showKeywords(); } );
    counter_->start();
}

void AiPanel::showKeywords()
{
    // More lines than that are not about a single event
    static const qint64 TOO_MANY = 1000;

    const std::vector<qint64> counts = counter_ ? counter_->counts() : std::vector<qint64>();
    for ( int i = 0; i < keywords_.size(); ++i ) {
        QString count;
        if ( !counts.empty() ) {
            const qint64 nb = counts[ static_cast<size_t>( i ) ];
            count = tr( "%1 lines" ).arg( nb )
                + ( nb == 0 ? tr( " (not in the log)" ) :
                    nb > TOO_MANY ? tr( " (probably not only this event)" ) : QString() ) + "  ";
        }
        appendResult( count + keywords_[i].comment + "<>" + keywords_[i].pattern + "\n" );
    }
    if ( counter_ && counts.empty() )
        appendResult( tr( "[The lines have not been counted]" ) + "\n" );

    const QList<Keyword> keywords = keywords_;
    emit keywordsSuggested( keywords );
    endRun( tr( "%1 keywords suggested in %2 s" ).arg( keywords.size() )
            .arg( elapsed_.elapsed() / 1000 ) );
}

bool AiPanel::createWorkingDirectory()
{
    workingDirectory_.reset( new QTemporaryDir );
    return workingDirectory_->isValid();
}

void AiPanel::startProcess( const QStringList& arguments, const QString& prompt )
{
    // (it can already contain the search results)
    if ( !workingDirectory_ && !createWorkingDirectory() ) {
        endRun( tr( "Cannot create a temporary directory" ) );
        return;
    }

    outputReceived_ = false;
    decoder_.reset( QTextCodec::codecForName( "UTF-8" )->makeDecoder() );

    runProcess_.setProcessEnvironment( AiCli::environmentFor( executable_ ) );
    runProcess_.setWorkingDirectory( workingDirectory_->path() );
    runProcess_.start( executable_, arguments );
    // The prompt goes through stdin: it can be long and must not be visible
    // in the list of processes.
    runProcess_.write( prompt.toUtf8() );
    runProcess_.closeWriteChannel();
}

void AiPanel::stop()
{
    if ( phase_ == Phase::Idle || stopRequested_ )
        return;

    stopRequested_ = true;
    updateState();

    if ( phase_ == Phase::Counting ) {
        // (the keywords are already known)
        counter_->interrupt();
        return;
    }
    if ( phase_ == Phase::Extraction ) {
        // The end of the thread is notified
        extractor_->interrupt();
        return;
    }

    runProcess_.requestStop();
    // Only kill this run, not one started later
    const qint64 pid = runProcess_.processId();
    QTimer::singleShot( KILL_DELAY_MS, this, [this, pid]() {
        if ( phase_ != Phase::Idle && stopRequested_ && runProcess_.processId() == pid )
            runProcess_.forceStop();
    } );
}

void AiPanel::readOutput()
{
    const QString text = decoder_->toUnicode( runProcess_.readAllStandardOutput() );
    if ( !text.isEmpty() ) {
        outputReceived_ = true;
        // The other answers are not for the user
        if ( phase_ == Phase::Question )
            appendResult( text );
        else
            answer_ += text;
    }
}

void AiPanel::runFinished( int exit_code, QProcess::ExitStatus status )
{
    readOutput();
    const QString errors = QString::fromUtf8( runProcess_.readAllStandardError() );

    if ( stopRequested_ ) {
        appendResult( tr( "[Stopped]" ) );
        endRun( tr( "Stopped" ) );
    }
    else if ( status != QProcess::NormalExit || exit_code != 0 ) {
        appendResult( tr( "[Failed, exit code %1]" ).arg( exit_code )
                + "\n" + lastLines( answer_ + "\n" + errors, 20 ) );
        endRun( tr( "Failed" ) );
    }
    else if ( phase_ != Phase::Question ) {
        answerReceived();
    }
    else {
        if ( !outputReceived_ )
            appendResult( tr( "[No answer]" ) + "\n" + lastLines( errors, 20 ) );
        endRun( tr( "Done in %1 s" ).arg( elapsed_.elapsed() / 1000 ) );
    }
}

void AiPanel::runError( QProcess::ProcessError error )
{
    // In the other cases, finished() is sent as well
    if ( error == QProcess::FailedToStart ) {
        appendResult( tr( "[Cannot start %1: %2]" )
                .arg( executable_, runProcess_.errorString() ) );
        endRun( tr( "Failed" ) );
    }
}

void AiPanel::endRun( const QString& status )
{
    // (the user has stopped, or the AI has failed)
    if ( queue_.size() > 0 && selected_.size() > 1 )
        appendResult( "\n" + tr( "[%1 of the %2 selected sequences are not analysed]" )
                .arg( queue_.size() ).arg( selected_.size() ) );
    queue_.clear();

    // (can be large)
    keywordRequest_ = KeywordRequest();
    keywords_.clear();
    if ( counter_ )
        // (this can be called by its last signal)
        counter_.release()->deleteLater();
    phase_ = Phase::Idle;
    elapsedTimer_.stop();
    workingDirectory_.reset();
    current_.reset();
    repetitionReport_.reset();
    faultReport_.reset();
    answer_.clear();
    statusLabel_->setText( status );
    updateState();
}

void AiPanel::updateElapsedTime()
{
    const qint64 seconds = elapsed_.elapsed() / 1000;
    switch ( phase_ ) {
        case Phase::Search:
            statusLabel_->setText( ( current_->scenario.isEmpty() ?
                        tr( "2/3 Tracing back the sequences... %1 s" ) :
                        tr( "2/3 Looking for the scenario... %1 s" ) ).arg( seconds ) );
            break;
        case Phase::Analysis:
            statusLabel_->setText( ( selected_.size() > 1 ?
                        tr( "3/3 Analysing the sequences (%1 of %2)..." )
                            .arg( selected_.indexOf( queue_.value( 0 ) ) + 1 ).arg( selected_.size() ) :
                        tr( "3/3 Analysing the sequence..." ) )
                    + tr( " %1 s" ).arg( seconds ) );
            break;
        case Phase::Keywords:
            statusLabel_->setText( tr( "Looking for keywords... %1 s" ).arg( seconds ) );
            break;
        case Phase::Question:
            statusLabel_->setText( tr( "Running... %1 s" ).arg( seconds ) );
            break;
        default:
            break;
    }
}

//
// Scenario analysis
//

void AiPanel::loadScenarios()
{
    const bool events = usesEvents();
    const QString current = scenarioBox_->currentText();
    scenarioLabel_->setText( events ? tr( "Event:" ) : tr( "Scenario:" ) );
    scenarioBox_->setToolTip( ( events ?
                tr( "Events recommended for the module chosen next to Repetitions, or read from %1" ) :
                tr( "Scenarios read from %1, then those recommended for the module chosen next "
                    "to Repetitions" ) ).arg( ScenarioList::fileName() ) );

    QSignalBlocker blocker( scenarioBox_ );
    scenarioBox_->clear();
    scenarioBox_->addItem( QString::fromUtf8( "직접 입력" ) );
    const auto add = [this]( const Scenario& scenario ) {
        scenarioBox_->addItem( scenario.name, scenario.description );
        scenarioBox_->setItemData( scenarioBox_->count() - 1, scenario.description,
                Qt::ToolTipRole );
        scenarioBox_->setItemData( scenarioBox_->count() - 1, scenario.module, MODULE_ROLE );
    };
    const QList<Scenario> from_file = ScenarioList::load();
    for ( const Scenario& scenario : from_file )
        if ( scenario.module.isEmpty() && !events )
            add( scenario );

    // Those of the module, or of all of them
    const RepetitionTopic chosen = topics_.value( topicBox_->currentIndex() );
    for ( const RepetitionTopic& topic : topics_ ) {
        if ( chosen.kind != RepetitionTopic::All && topic.name != chosen.name )
            continue;
        const QList<Scenario> scenarios = ScenarioList::recommended(
                events ? ScenarioList::eventsOf( topic.name ) : topic.name, from_file );
        if ( scenarios.isEmpty() )
            continue;
        scenarioBox_->addItem( QString::fromUtf8( "── 추천: %1 ──" ).arg( topic.name ) );
        qobject_cast<QStandardItemModel*>( scenarioBox_->model() )
            ->item( scenarioBox_->count() - 1 )->setEnabled( false );
        for ( const Scenario& scenario : scenarios )
            add( scenario );
    }
    scenarioBox_->setCurrentIndex( qMax( 0, scenarioBox_->findText( current ) ) );
}

void AiPanel::topicChanged()
{
    loadScenarios();
}

bool AiPanel::isUsbScenario() const
{
    return chosenScenario_.module.isEmpty()
        || chosenScenario_.module.compare( "USB", Qt::CaseInsensitive ) == 0;
}

QString AiPanel::scenarioPrompt( bool with_question ) const
{
    // (all at once, as the scenario can contain a %)
    return ( with_question && !isUsbScenario() ) ? QString::fromUtf8(
            "로그에서 다음 시나리오가 일어난 곳을 모두 찾아, 관련된 로그 줄을 시각 순서로 보여주고 "
            "정상인지 문제가 있는지 설명해줘. 로그에 없으면 없다고 해줘.\n\n시나리오(%1): %2" )
        .arg( chosenScenario_.module, chosenScenario_.description ) : chosenScenario_.description;
}

void AiPanel::loadTopics()
{
    const QString current = topicBox_->currentText();

    QSignalBlocker blocker( topicBox_ );
    topicBox_->clear();
    topics_ = RepetitionTopics::load();
    for ( const RepetitionTopic& topic : topics_ ) {
        topicBox_->addItem( topic.name );
        if ( !topic.error.isEmpty() ) {
            const int index = topicBox_->count() - 1;
            topicBox_->setItemData( index, topic.error, Qt::ToolTipRole );
            qobject_cast<QStandardItemModel*>( topicBox_->model() )
                ->item( index )->setEnabled( false );
        }
    }
    topicBox_->setCurrentIndex( qMax( 0, topicBox_->findText( current ) ) );
    loadScenarios();
}

AiPanel::Task AiPanel::task() const
{
    return static_cast<Task>( taskBox_->currentData().toInt() );
}

Context AiPanel::input() const
{
    return static_cast<Context>( inputBox_->currentData().toInt() );
}

void AiPanel::taskChanged()
{
    // The scenario is unknown when it is traced back: a prompt left from a
    // previous run would influence the AI.
    promptEdit_->setEnabled( task() != Task::TraceBack );

    // Unless the user has changed it
    const QString prompt = promptEdit_->toPlainText();
    const bool from_list = !prompt.isEmpty()
        && ( prompt == scenarioPrompt( true ) || prompt == scenarioPrompt( false ) );
    if ( usesEvents() != eventsListed_ ) {
        // A scenario is not an event
        eventsListed_ = usesEvents();
        if ( from_list )
            promptEdit_->clear();
        chosenScenario_ = Scenario();
        scenarioBox_->setCurrentIndex( 0 );
        loadScenarios();
    }
    else if ( from_list && task() != Task::TraceBack ) {
        promptEdit_->setPlainText( scenarioPrompt( task() == Task::Prompt ) );
    }

    // A prompt can be used without any log. For keywords, the AI then uses what it knows.
    const bool needs_input = task() != Task::Prompt && task() != Task::Keywords;
    const int none = inputBox_->findData( static_cast<int>( Context::None ) );
    const int whole = inputBox_->findData( static_cast<int>( Context::File ) );
    qobject_cast<QStandardItemModel*>( inputBox_->model() )
        ->item( none )->setEnabled( !needs_input );
    if ( needs_input && inputBox_->currentIndex() == none ) {
        inputBox_->setCurrentIndex( whole );
        automaticInput_ = true;
    }
    else if ( !needs_input && automaticInput_ ) {
        // Do not send the log if the user did not ask for it
        inputBox_->setCurrentIndex( none );
    }
}

void AiPanel::inputChanged()
{
    automaticInput_ = false;
}

bool AiPanel::readInput()
{
    inputLines_ = Lines();
    restricted_ = ( input() == Context::Selection || input() == Context::Results );
    if ( !restricted_ )
        return true;

    inputLines_ = getLines_( input() );
    if ( !inputLines_.error.isEmpty() ) {
        statusLabel_->setText( inputLines_.error );
        return false;
    }
    inputLines_.description = inputBox_->currentText() + " - " + inputLines_.description;
    return true;
}

void AiPanel::scenarioChosen( int index )
{
    chosenScenario_ = Scenario{ scenarioBox_->itemText( index ),
        scenarioBox_->itemData( index ).toString(),
        scenarioBox_->itemData( index, MODULE_ROLE ).toString() };
    if ( !usesEvents() )
        taskBox_->setCurrentIndex( taskBox_->findData( static_cast<int>(
                        isUsbScenario() ? Task::Scenario : Task::Prompt ) ) );
    if ( index > 0 )
        promptEdit_->setPlainText( scenarioPrompt( task() == Task::Prompt ) );
    else
        promptEdit_->setFocus();
}

void AiPanel::startScenario( const QString& scenario, bool search_again )
{
    const auto log = getLog_();
    if ( !log || log->getNbLine() == 0 ) {
        statusLabel_->setText( tr( "The log is empty" ) );
        return;
    }

    if ( !readInput() )
        return;

    const QString tool = providerBox_->currentText() + " - "
        + ( model().isEmpty() ? modelBox_->itemText( 0 ) : model() );
    // (a search uses many tokens)
    if ( !search_again && sequences_ && sequences_->base->scenario == scenario
            && sequences_->base->tool == tool
            && sequences_->base->logFile == getLogFile_()
            && sequences_->fileSize == log->getFileSize()
            && sequences_->fileDate == log->getLastModifiedDate()
            && sequences_->restricted == restricted_
            && sequences_->lines.lines == inputLines_.lines.lines
            && sequences_->lines.repetitions == inputLines_.lines.repetitions ) {
        chooseOccurrences( Chooser::FromRun );
        return;
    }

    current_ = std::make_shared<AnalysisReport>();
    current_->scenario = scenario;
    current_->input = inputLines_.description;
    // (replaced by the title of the sequence later)
    current_->name = scenario.isEmpty() ? taskBox_->currentText() : ( scenarioBox_->currentIndex() > 0
            && scenarioBox_->currentData().toString() == scenario ) ?
        scenarioBox_->currentText() : scenario.simplified().left( 40 );
    current_->logFile = getLogFile_();
    current_->tool = tool;

    if ( !resultView_->document()->isEmpty() )
        appendResult( "\n\n" );
    appendResult( QString( "[%1 - %2 - %3]\n" ).arg( current_->tool, taskBox_->currentText(),
                restricted_ ? inputLines_.description : inputBox_->currentText() )
            + ( scenario.isEmpty() ? QString() :
                "> " + QString( scenario ).replace( "\n", "\n> " ) + "\n" ) + "\n" );

    startExtraction( log );
}

void AiPanel::findLogRepetitions()
{
    const auto log = getLog_();
    if ( phase_ != Phase::Idle )
        return;
    if ( !log || log->getNbLine() == 0 ) {
        statusLabel_->setText( tr( "The log is empty" ) );
        return;
    }

    const RepetitionTopic topic = topics_.value( topicBox_->currentIndex() );
    if ( !topic.error.isEmpty() ) {
        statusLabel_->setText( tr( "Error in the regular expression of %1: %2" )
                .arg( topic.name, topic.error ) );
        return;
    }
    if ( !readInput() )
        return;

    if ( !resultView_->document()->isEmpty() )
        appendResult( "\n\n" );
    appendResult( "[" + tr( "Repetitions" ) + " - " + topic.name
            + ( restricted_ ? " - " + inputLines_.description : QString() ) + "]\n" );
    repetitionReport_ = std::make_shared<RepetitionReport>();
    repetitionReport_->topic = topic;
    repetitionReport_->input = inputLines_.description;
    startExtraction( log );
}

void AiPanel::showRepetitions()
{
    const std::shared_ptr<RepetitionReport> current = repetitionReport_;
    const RepetitionReport& report = *current;
    if ( report.repetitions.isEmpty() ) {
        appendResult( tr( "No repetition found" ) );
        endRun( tr( "No repetition found" ) );
        return;
    }

    QString error;
    const QString directory = report.save( &error );
    appendResult( tr( "%1 repetitions found" ).arg( report.repetitions.size() )
            + ( report.groups.isEmpty() ? QString() :
                tr( ", %1 groups of several modules" ).arg( report.groups.size() ) )
            + ( report.nbOmitted == 0 ? QString() :
                tr( " (%1 others with less lines are not displayed)" ).arg( report.nbOmitted ) ) + "\n"
            + ( directory.isEmpty() ? tr( "[Not saved: %1]" ).arg( error ) :
                tr( "Saved in %1" ).arg( directory ) ) );
    endRun( tr( "%1 repetitions found" ).arg( report.repetitions.size() ) );

    auto window = new RepetitionWindow( report, directory, this );
    connect( window, &RepetitionWindow::sectionsRequested, this, &AiPanel::sectionsRequested );
    connect( window, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );
    window->show();
}

void AiPanel::findFaults()
{
    const auto log = getLog_();
    if ( phase_ != Phase::Idle )
        return;
    if ( !log || log->getNbLine() == 0 ) {
        statusLabel_->setText( tr( "The log is empty" ) );
        return;
    }

    if ( !resultView_->document()->isEmpty() )
        appendResult( "\n\n" );
    appendResult( "[" + tr( "Faults" ) + "]\n" );
    // What explains a fault can be anywhere, so the input is not used
    restricted_ = false;
    inputLines_ = Lines();
    faultReport_ = std::make_shared<FaultReport>();
    startExtraction( log );
}

void AiPanel::showFaults()
{
    const std::shared_ptr<FaultReport> report = faultReport_;
    const auto boot_reasons = [this, &report]() {
        for ( const Fault::Detail& reason : report->bootReasons )
            appendResult( QString( "L%1 %2: %3\n" ).arg( reason.line + 1 )
                    .arg( reason.name, reason.value ) );
    };
    for ( const QString& file : report->files )
        appendResult( tr( "Also using %1" ).arg( file ) + "\n" );
    if ( report->faults.isEmpty() ) {
        appendResult( tr( "No crash, ANR, watchdog, kernel panic, deadlock or low memory found" ) + "\n" );
        boot_reasons();
        endRun( tr( "No fault found" ) );
        return;
    }

    QString error;
    const QString directory = report->save( &error );
    int nb_certain = 0;
    for ( int i = 0; i < report->faults.size(); ++i ) {
        const Fault& fault = report->faults[i];
        nb_certain += fault.certain;
        // (the window has all of them)
        if ( i < 10 )
            appendResult( QString( "F%1 %2 [%3] %4\n" ).arg( QString::number( i + 1 ),
                        fault.lineText(), fault.kindName(), fault.title ) );
    }
    boot_reasons();
    const QString summary = tr( "%1 faults found, %2 suspected" ).arg( nb_certain )
        .arg( report->faults.size() - nb_certain );
    appendResult( summary + "\n" + ( directory.isEmpty() ?
                tr( "[Not saved: %1]" ).arg( error ) : tr( "Saved in %1" ).arg( directory ) ) );
    endRun( summary );

    auto window = new FaultWindow( *report, directory, this );
    connect( window, &FaultWindow::sectionsRequested, this, &AiPanel::sectionsRequested );
    connect( window, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );
    connect( window, &FaultWindow::explanationRequested, this, [this, window]( const Fault& fault ) {
        const QString problem = explainFault( fault );
        window->setStatus( problem.isEmpty() ?
                tr( "The answer will be displayed in the AI panel" ) : problem );
    } );
    window->show();
}

QString AiPanel::explainFault( const Fault& fault )
{
    if ( phase_ != Phase::Idle )
        return tr( "The AI panel is busy" );
    if ( executable_.isEmpty() )
        return tr( "There is no AI tool" );
    const auto log = getLog_();
    // (it can have been reloaded)
    if ( !log || ( fault.file.isEmpty() && log->getNbLine() <= fault.line ) )
        return tr( "The log has changed" );

    // The main lines first, in case all the others are too long
    QString text = "Main lines:\n";
    for ( const auto& line : fault.keyLines )
        text += "L" + QString::number( line.first + 1 ) + " " + line.second + "\n";
    // (it can be from another file, given with the log)
    if ( !fault.stack.isEmpty() )
        text += "\nStack:\n" + fault.stack.join( "\n" ) + "\n";
    const auto ranges = fault.file.isEmpty() ? fault.ranges : QList<QPair<qint64, qint64>>();
    if ( !ranges.isEmpty() )
        text += "\nExtract of the log:\n";
    qint64 next = 0;
    for ( const auto& range : ranges ) {
        for ( qint64 line = qMax( next, range.first ); line <= range.second
                && line < log->getNbLine(); ++line ) {
            if ( line != next )
                text += "...\n";
            text += "L" + QString::number( line + 1 ) + " " + log->getLineString( line ).left( 1000 )
                + "\n";
            next = line + 1;
            if ( text.length() > AiCli::MAX_SELECTION_LENGTH )
                break;
        }
    }

    phase_ = Phase::Question;
    stopRequested_ = false;
    if ( !resultView_->document()->isEmpty() )
        appendResult( "\n\n" );
    appendResult( QString( "[%1 - %2 - %3]\n> %4\n\n" ).arg( providerBox_->currentText(),
                model().isEmpty() ? modelBox_->itemText( 0 ) : model(), fault.kindName(), fault.title ) );
    elapsed_.start();
    elapsedTimer_.start( 1000 );
    updateElapsedTime();
    updateState();
    startProcess( AiCli::runArguments( provider(), model(), Context::None, QString() ),
            FaultReport::prompt( fault ) + "\n<log>\n" + text.left( AiCli::MAX_SELECTION_LENGTH )
            + "\n</log>\n" );
    return QString();
}

void AiPanel::startExtraction( std::shared_ptr<const LogData> log )
{
    phase_ = Phase::Extraction;
    stopRequested_ = false;

    elapsed_.start();
    elapsedTimer_.start( 1000 );
    extractionProgressed( 0 );
    updateState();

    extractor_.reset( new UsbLogExtractor( log, getLogFile_() ) );
    if ( restricted_ )
        extractor_->setLines( inputLines_.lines );
    // The state of the screen can be a condition of the scenario
    static const QRegularExpression screen_lock( QString::fromUtf8(
                "잠금|잠긴|unlock|keyguard|lock ?screen" ), QRegularExpression::CaseInsensitiveOption );
    if ( current_ && current_->scenario.contains( screen_lock ) )
        extractor_->keepScreenLock();
    if ( const auto report = repetitionReport_ ) {
        if ( report->topic.kind != RepetitionTopic::Usb )
            extractor_->setTopic( QRegularExpression( report->topic.pattern,
                        QRegularExpression::CaseInsensitiveOption ) );
        // (it can take a few seconds for a large log)
        extractor_->setNextStep( [report]( const UsbTimeline& timeline ) {
            report->find( timeline ); } );
    }
    if ( const auto report = faultReport_ ) {
        const auto detector = std::make_shared<FaultDetector>();
        extractor_->setLineReader( [detector]( qint64 line, const QString& text ) {
            detector->addLine( line, text ); } );
        UsbLogExtractor* const extractor = extractor_.get();
        const QString log_file = getLogFile_();
        extractor_->setNextStep( [detector, report, extractor, log_file]( const UsbTimeline& timeline ) {
            report->files = addAnrFiles( detector.get(), log_file,
                    [extractor]() { return extractor->isInterrupted(); } );
            detector->finish( timeline.clock );
            report->faults = detector->faults();
            report->bootReasons = detector->bootReasons();
        } );
    }
    connect( extractor_.get(), SIGNAL( progressed( int ) ),
            this, SLOT( extractionProgressed( int ) ) );
    connect( extractor_.get(), SIGNAL( finished() ),
            this, SLOT( extractionFinished() ) );
    extractor_->start();
}

void AiPanel::extractionProgressed( int percent )
{
    if ( phase_ == Phase::Extraction && faultReport_ )
        statusLabel_->setText( tr( "Looking for faults... %1%" ).arg( percent ) );
    else if ( phase_ == Phase::Extraction && repetitionReport_ )
        statusLabel_->setText( percent < 100 ? tr( "Reading the log... %1%" ).arg( percent ) :
                tr( "Looking for repetitions..." ) );
    else if ( phase_ == Phase::Extraction )
        statusLabel_->setText( ( current_ ? tr( "1/3 Extracting the USB log... %1%" ) :
                    tr( "Extracting the USB log... %1%" ) ).arg( percent ) );
}

void AiPanel::extractionFinished()
{
    if ( phase_ != Phase::Extraction )
        return;

    if ( stopRequested_ ) {
        appendResult( tr( "[Stopped]" ) );
        endRun( tr( "Stopped" ) );
        return;
    }

    if ( faultReport_ ) {
        showFaults();
        return;
    }

    const UsbTimeline timeline = extractor_->timeline();
    const int nb_lines = timeline.entries.size();
    // (empty for all the lines)
    const QString topic = !repetitionReport_ ? QString( "USB" ) :
        repetitionReport_->topic.kind == RepetitionTopic::All ? QString() :
        repetitionReport_->topic.name;
    if ( nb_lines == 0 ) {
        appendResult( restricted_ && repetitionReport_
                && repetitionReport_->topic.kind == RepetitionTopic::Custom ?
                tr( "[None of these lines is about %1]" ).arg( topic ) : restricted_ ?
                tr( "[None of these lines is from logcat or the kernel log]" ) :
                tr( "[There is no line related to %1 in this log]" ).arg( topic ) );
        endRun( tr( "No %1 log" ).arg( topic ).simplified() );
        return;
    }

    if ( restricted_ ) {
        const int nb_input = inputLines_.lines.size();
        appendResult( tr( "%1 of the %2 input lines are used" ).arg( nb_lines ).arg( nb_input ) );
        if ( repetitionReport_ && repetitionReport_->topic.kind == RepetitionTopic::Custom )
            appendResult( tr( " (the others are not about %1, repeated, or not from logcat or "
                        "the kernel log)" ).arg( topic ) );
        else if ( nb_input > UsbLogExtractor::MAX_KEPT_LINES
                && !( repetitionReport_ && repetitionReport_->topic.kind == RepetitionTopic::All ) )
            appendResult( tr( " (only the ones about USB, as there are too many)" ) );
        else if ( nb_lines < nb_input )
            appendResult( tr( " (the others are repeated, or not from logcat or the kernel log)" ) );
        appendResult( "\n" );
    }
    else {
        appendResult( tr( "%1 %2 lines found" ).arg( nb_lines ).arg( topic ).simplified() + "\n" );
        for ( const QString& file : timeline.files.mid( 1 ) )
            appendResult( tr( "Also using %1" ).arg( file ) + "\n" );
    }
    // (there is only a scenario if the AI is needed)
    if ( !current_ ) {
        showRepetitions();
        return;
    }

    current_->timeline = timeline;
    repetitions_ = findRepetitions( timeline, 0, nb_lines - 1 );
    phase_ = Phase::Search;
    retried_ = false;
    askScenario();
}

void AiPanel::askScenario( const QString& previous_error )
{
    int omitted = 0;
    QString prompt = ( phase_ == Phase::Search ) ?
        UsbAnalysis::occurrencesPrompt( current_->scenario, current_->timeline,
                repetitions_, &omitted ) :
        UsbAnalysis::analysisPrompt( current_->scenario, current_->timeline,
                current_->occurrence, repetitions_, &omitted, sequences_->occurrences );

    if ( !previous_error.isEmpty() )
        prompt += "\nYour previous answer could not be used: " + previous_error
            + ". Answer again with only the JSON object described above.\n";
    else if ( omitted > 0 )
        appendResult( tr( "The log is too long: the %1 oldest or least useful lines "
                    "are not sent to the AI" )
                .arg( omitted ) + "\n" );

    answer_.clear();
    updateElapsedTime();
    // Everything needed is in the prompt, so the AI has no access to files
    startProcess( AiCli::runArguments( provider(), model(), Context::None, QString() ),
            prompt );
}

void AiPanel::retry( const QString& error )
{
    LOG(logWARNING) << "AiPanel: unusable answer: " << error.toStdString();
    if ( retried_ ) {
        appendResult( tr( "[The answer of the AI cannot be used: %1]" ).arg( error )
                + "\n" + lastLines( answer_, 20 ) );
        endRun( tr( "Failed" ) );
        return;
    }
    retried_ = true;
    // (not from the slot called by the process which has just finished)
    QTimer::singleShot( 0, this, [this, error]() {
        if ( stopRequested_ ) {
            appendResult( tr( "[Stopped]" ) );
            endRun( tr( "Stopped" ) );
        }
        else if ( phase_ == Phase::Keywords ) {
            askKeywords( error );
        }
        else {
            askScenario( error );
        }
    } );
}

void AiPanel::answerReceived()
{
    if ( phase_ == Phase::Keywords ) {
        keywordsReceived();
        return;
    }

    QString error;
    QList<UsbAnalysis::Occurrence> occurrences;
    UsbAnalysis::Result result;

    bool valid = ( phase_ == Phase::Search ) ?
        UsbAnalysis::parseOccurrences( answer_, current_->timeline, &occurrences, &error ) :
        UsbAnalysis::parseResult( answer_, current_->timeline, current_->occurrence,
                repetitions_, current_->scenario.isEmpty(), &result, &error );

    // Ask once for the layers left out, then accept the answer
    if ( valid && !retried_ && !result.missingLayers.isEmpty() ) {
        valid = false;
        error = "the log has lines for these layers, but there is no step for them: "
            + result.missingLayers.join( ", " );
    }

    if ( !valid ) {
        retry( error );
        return;
    }

    if ( phase_ == Phase::Analysis ) {
        finishScenario( result );
    }
    else if ( occurrences.isEmpty() ) {
        const bool trace_back = current_->scenario.isEmpty();
        appendResult( trace_back ? tr( "[There is no USB sequence in this log]" ) :
                tr( "[This scenario does not happen in this log]" ) );
        endRun( trace_back ? tr( "No sequence found" ) : tr( "Scenario not found" ) );
    }
    else {
        const auto log = getLog_();
        sequences_ = std::make_shared<Sequences>( Sequences{ current_, restricted_,
                inputLines_.lines, log ? log->getFileSize() : 0,
                log ? log->getLastModifiedDate() : QDateTime(), occurrences, {} } );
        for ( int i = 0; i < occurrences.size(); ++i )
            sequences_->analyses << SavedAnalysis();
        selected_.clear();
        if ( occurrences.size() == 1 ) {
            phase_ = Phase::Choice;
            QTimer::singleShot( 0, this, [this]() { analyseSelected( { 0 } ); } );
        }
        else {
            chooseOccurrences( Chooser::AfterSearch );
        }
    }
}

void AiPanel::chooseAgain()
{
    if ( phase_ == Phase::Idle && sequences_ )
        chooseOccurrences( Chooser::FromButton );
}

void AiPanel::chooseOccurrences( Chooser chooser )
{
    const QString previous_status = statusLabel_->text();
    phase_ = Phase::Choice;
    updateState();
    statusLabel_->setText( tr( "Choose the sequences" ) );
    // The dialog is used to stop
    stopButton_->setEnabled( false );

    const auto sequences = sequences_;
    const auto& occurrences = sequences->occurrences;
    const auto& entries = sequences->base->timeline.entries;

    auto dialog = new QDialog( this );
    dialog->setObjectName( "aiOccurrences" );
    dialog->setAttribute( Qt::WA_DeleteOnClose );
    dialog->setWindowTitle( sequences->base->scenario.isEmpty() ?
            tr( "%1 sequences found in the log" ).arg( occurrences.size() ) :
            tr( "%1 occurrences of the scenario" ).arg( occurrences.size() )
                + " - " + sequences->base->name );

    auto list = new QTreeWidget;
    list->setRootIsDecorated( false );
    list->setSelectionMode( QAbstractItemView::ExtendedSelection );
    list->setAllColumnsShowFocus( true );
    list->setHeaderLabels( { tr( "Start" ), tr( "End" ), tr( "Analysed" ),
            tr( "Occurrence" ), tr( "Description" ) } );
    for ( int i = 0; i < occurrences.size(); ++i ) {
        auto item = new QTreeWidgetItem( list, {
                entries[occurrences[i].first].fullTime(),
                entries[occurrences[i].last].fullTime(),
                sequences->analyses[i].report ? tr( "Yes" ) : QString(),
                occurrences[i].title, occurrences[i].summary } );
        item->setToolTip( 4, occurrences[i].summary );
    }
    for ( int i = 0; i < 4; ++i )
        list->resizeColumnToContents( i );

    // Propose the last ones chosen, or the most recent one. Those without a wall clock
    // time are at the end of the list, but they are older.
    int latest = 0;
    const auto group = [&]( int index ) {
        return entries[occurrences[index].first].clockGroup();
    };
    while ( latest + 1 < occurrences.size() && group( latest + 1 ) == group( 0 ) )
        ++latest;
    const QList<int> proposed =
        ( chooser == Chooser::AfterSearch || selected_.isEmpty() ) ? QList<int>{ latest } : selected_;
    list->setCurrentItem( list->topLevelItem( proposed.last() ) );
    for ( int index : proposed )
        list->topLevelItem( index )->setSelected( true );

    auto status = new QLabel;
    status->setObjectName( "aiOccurrencesStatus" );
    auto buttons = new QDialogButtonBox( QDialogButtonBox::Ok | QDialogButtonBox::Cancel );
    QPushButton* ok = buttons->button( QDialogButtonBox::Ok );

    const auto selection = [list]() {
        QList<int> indexes;
        for ( int i = 0; i < list->topLevelItemCount(); ++i )
            if ( list->topLevelItem( i )->isSelected() )
                indexes << i;
        return indexes;
    };
    const auto update = [this, selection, sequences, status, ok]() {
        const QList<int> indexes = selection();
        int nb_new = 0;
        for ( int index : indexes )
            nb_new += !sequences->analyses[index].report;
        const bool can_analyse = !executable_.isEmpty();
        ok->setText( nb_new > 0 ? tr( "Analyse" ) : tr( "Show" ) );
        ok->setEnabled( !indexes.isEmpty() && ( nb_new == 0 || can_analyse ) );
        status->setText( tr( "%1 selected, %2 to analyse with the AI. "
                    "Ctrl+click or Shift+click to select several of them." )
                .arg( indexes.size() ).arg( nb_new )
                + ( nb_new > 0 && !can_analyse ?
                    " " + tr( "The AI tool is not available." ) : QString() ) );
    };
    connect( list, &QTreeWidget::itemSelectionChanged, dialog, update );
    update();

    connect( buttons, SIGNAL( accepted() ), dialog, SLOT( accept() ) );
    connect( buttons, SIGNAL( rejected() ), dialog, SLOT( reject() ) );
    connect( list, &QTreeWidget::itemDoubleClicked, ok, &QPushButton::click );
    const int SEARCH_AGAIN = 2;
    if ( chooser == Chooser::FromRun ) {
        auto again = buttons->addButton( tr( "Search again" ), QDialogButtonBox::ResetRole );
        again->setObjectName( "aiSearchAgain" );
        again->setAutoDefault( false );
        again->setToolTip( tr( "Look for the sequences in the log again with the AI" ) );
        connect( again, &QPushButton::clicked, dialog,
                [dialog, SEARCH_AGAIN]() { dialog->done( SEARCH_AGAIN ); } );
    }

    auto layout = new QVBoxLayout;
    layout->addWidget( list );
    layout->addWidget( status );
    layout->addWidget( buttons );
    dialog->setLayout( layout );
    dialog->resize( 1000, 360 );

    connect( dialog, &QDialog::finished, this,
            [this, selection, sequences, chooser, previous_status, SEARCH_AGAIN]( int code ) {
        const QList<int> indexes = selection();
        if ( code == QDialog::Accepted && !indexes.isEmpty() ) {
            if ( chooser != Chooser::AfterSearch ) {
                stopRequested_ = false;
                elapsed_.start();
                appendResult( "\n\n[" + ( sequences->base->scenario.isEmpty() ?
                            tr( "Sequences found in the log" ) : sequences->base->name ) + "]\n" );
            }
            analyseSelected( indexes );
        }
        else if ( code == SEARCH_AGAIN ) {
            endRun( QString() );
            startScenario( sequences->base->scenario, true );
        }
        else if ( chooser == Chooser::AfterSearch ) {
            appendResult( tr( "[Stopped]" ) );
            endRun( tr( "Stopped" ) );
        }
        else {
            endRun( previous_status );
        }
    } );
    dialog->open();
}

void AiPanel::analyseSelected( const QList<int>& indexes )
{
    selected_ = indexes;
    queue_.clear();
    for ( int index : indexes )
        if ( !sequences_->analyses[index].report )
            queue_ << index;
    updateAnalyses();

    if ( queue_.isEmpty() ) {
        appendResult( tr( "%1 sequences already analysed" ).arg( indexes.size() ) );
        endRun( tr( "%1 sequences displayed" ).arg( indexes.size() ) );
        showDiagram();
        return;
    }
    elapsedTimer_.start( 1000 );
    analyseNext();
}

void AiPanel::updateAnalyses()
{
    QList<SavedAnalysis> finished;
    for ( int index : selected_ )
        if ( sequences_->analyses[index].report )
            finished << sequences_->analyses[index];
    // (the previous ones can still be displayed in the meantime)
    if ( !finished.isEmpty() )
        analyses_ = finished;
}

void AiPanel::analyseNext()
{
    if ( stopRequested_ ) {
        appendResult( tr( "[Stopped]" ) );
        endRun( tr( "Stopped" ) );
        return;
    }

    const UsbAnalysis::Occurrence occurrence = sequences_->occurrences[queue_.first()];
    current_ = std::make_shared<AnalysisReport>( *sequences_->base );
    // (the user can have changed it since the search)
    current_->tool = providerBox_->currentText() + " - "
        + ( model().isEmpty() ? modelBox_->itemText( 0 ) : model() );
    current_->occurrence = occurrence;
    if ( current_->scenario.isEmpty() && !occurrence.title.isEmpty() )
        current_->name = occurrence.title;
    const auto& entries = current_->timeline.entries;
    appendResult( ( selected_.size() > 1 ? QString( "(%1/%2) " )
                .arg( selected_.indexOf( queue_.first() ) + 1 ).arg( selected_.size() ) : QString() )
            + entries[occurrence.first].fullTime() + " ~ "
            + entries[occurrence.last].fullTime() + "  " + occurrence.title + "\n" );

    const QStringList empty_layers =
        UsbAnalysis::layersWithoutLog( current_->timeline, occurrence );
    if ( !empty_layers.isEmpty() )
        appendResult( ( sequences_->restricted ?
                    tr( "No log for %1 in this period: it is not in the input lines, "
                        "so its lanes are empty" ) :
                    tr( "No log for %1 in this period: the files do not have any "
                        "line of it, so its lanes are empty" ) )
                .arg( empty_layers.join( ", " ) ) + "\n" );

    repetitions_ = findRepetitions( current_->timeline, occurrence.first, occurrence.last );
    phase_ = Phase::Analysis;
    retried_ = false;
    updateState();
    askScenario();
}

void AiPanel::finishScenario( const UsbAnalysis::Result& result )
{
    current_->result = result;

    QString error;
    const QString directory = current_->save( &error );
    sequences_->analyses[queue_.takeFirst()] = { current_, directory };
    updateAnalyses();

    for ( int i = 0; i < result.expected.size(); ++i ) {
        const auto& expected = result.expected[i];
        appendResult( QString::fromUtf8( "\n[예상 시나리오 %1] %2 (확신도: %3)\n  %4\n" )
                .arg( i + 1 ).arg( expected.title, expected.confidence, expected.reason ) );
    }
    appendResult( "\n" + result.summary + "\n\n"
            + tr( "%1 steps" ).arg( result.steps.size() )
            + ( result.repetitions.isEmpty() ? QString() :
                tr( ", %1 repetitions" ).arg( result.repetitions.size() ) ) );
    if ( result.rejected > 0 )
        appendResult( tr( " (%1 items of the AI ignored, as they do not match the log)" )
                .arg( result.rejected ) );
    appendResult( "\n" + ( directory.isEmpty() ?
                tr( "[Not saved: %1]" ).arg( error ) :
                tr( "Saved in %1" ).arg( directory ) ) );

    if ( !queue_.isEmpty() ) {
        appendResult( "\n\n" );
        updateState();
        // (not from the slot called by the process which has just finished)
        QTimer::singleShot( 0, this, [this]() { analyseNext(); } );
        return;
    }
    endRun( tr( "Done in %1 s" ).arg( elapsed_.elapsed() / 1000 ) );
}

void AiPanel::showDiagram()
{
    showWindow( true );
}

void AiPanel::showSteps()
{
    showWindow( false );
}

void AiPanel::showWindow( bool diagram )
{
    if ( analyses_.isEmpty() )
        return;

    auto window = new AnalysisWindow( diagram ? AnalysisWindow::Content::Diagram :
            AnalysisWindow::Content::Steps, analyses_, this );
    connect( window, SIGNAL( lineRequested( qint64 ) ),
            this, SIGNAL( lineRequested( qint64 ) ) );
    window->show();
}

// Enable the controls relevant to the current state
void AiPanel::updateState()
{
    providerBox_->setEnabled( phase_ == Phase::Idle );
    modelBox_->setEnabled( phase_ == Phase::Idle );
    detectButton_->setEnabled( phase_ == Phase::Idle );
    scenarioBox_->setEnabled( phase_ == Phase::Idle );
    sequencesButton_->setEnabled( phase_ == Phase::Idle && sequences_ != nullptr );
    diagramButton_->setEnabled( !analyses_.isEmpty() );
    stepsButton_->setEnabled( !analyses_.isEmpty() );
    repetitionsButton_->setEnabled( phase_ == Phase::Idle );
    faultsButton_->setEnabled( phase_ == Phase::Idle );
    topicBox_->setEnabled( phase_ == Phase::Idle );
    taskBox_->setEnabled( phase_ == Phase::Idle );
    inputBox_->setEnabled( phase_ == Phase::Idle );
    runButton_->setEnabled( phase_ == Phase::Idle && !executable_.isEmpty() );
    stopButton_->setEnabled( phase_ != Phase::Idle && !stopRequested_ );
}

void AiPanel::appendResult( const QString& text )
{
    // Don't touch the selection of the user, and only scroll if the end
    // was already visible.
    QScrollBar* bar = resultView_->verticalScrollBar();
    const bool at_end = ( bar->value() == bar->maximum() );

    QTextCursor cursor( resultView_->document() );
    cursor.movePosition( QTextCursor::End );
    cursor.insertText( text );

    if ( at_end )
        bar->setValue( bar->maximum() );
}
