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


#ifndef AIPANEL_H
#define AIPANEL_H

#include <functional>
#include <memory>
#include <vector>

#include <QDateTime>
#include <QElapsedTimer>
#include <QList>
#include <QProcess>
#include <QTemporaryDir>
#include <QTextDecoder>
#include <QTimer>
#include <QWidget>

#include "aicli.h"
#include "keywordlist.h"
#include "analysisreport.h"
#include "faultdetector.h"
#include "logsection.h"
#include "repetitiontopic.h"
#include "scenariolist.h"
#include "usbanalysis.h"

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QToolButton;
class LogData;
class KeywordCounter;
class ScenarioBox;

// Process run in its own process group (on Unix), so that it can be stopped
// with all its children: the tools are often wrappers around other processes.
class AiProcess : public QProcess
{
  Q_OBJECT

  public:
    // Ask the process and its children to exit
    void requestStop();
    // Kill the process and its children
    void forceStop();
    // Stop and wait for the end
    void stopAndWait();

  protected:
    void setupChildProcess() override;
};

// Panel used to ask questions about the log to an external AI tool.
// It is made of a prompt (left) and the result (right).
//
// The prompt can also be a USB scenario to look for. The analysis is then done in
// several steps: the USB lines are extracted from the log (without AI), the AI
// looks for the occurrences of the scenario, the user chooses some of them if there
// are several, and the AI describes each of them. What has been found is kept, so that
// the user can choose other ones later. It is also possible to do it without any
// scenario: the AI traces back the sequences from the log, and guesses it.
class AiPanel : public QWidget
{
  Q_OBJECT

  public:
    typedef std::function<QString()> TextProvider;
    // What is in the search results window
    struct Results {
        QString text;           // one line per result
        QString description;    // for the user
        QString error;          // why there is nothing to send, if so
    };
    typedef std::function<Results()> ResultsProvider;
    // Part of the log to use for a scenario
    struct Lines {
        ChosenLines lines;
        QString description;
        QString error;
    };
    // The argument is Context::Selection or Context::Results
    typedef std::function<Lines( AiCli::Context )> LinesProvider;
    typedef std::function<std::shared_ptr<const LogData>()> LogProvider;

    // The functions passed are called when a prompt is run to get the text
    // selected in the log, the name of the log file, the log itself, the
    // search results, and the lines selected or found.
    AiPanel( TextProvider selection, TextProvider log_file, LogProvider log,
            ResultsProvider results, LinesProvider lines,
            QWidget* parent = nullptr );
    ~AiPanel();

  public slots:
    // Reload the tool and model from the configuration
    void applyConfiguration();

  signals:
    // The user wants to see this line of the log
    void lineRequested( qint64 line );
    // The user wants to see these sections in the search results
    void sectionsRequested( const QList<LogSection>& sections, bool keep_results );
    // The AI suggests these keywords to look for an event
    void keywordsSuggested( const QList<Keyword>& keywords );

  protected:
    void showEvent( QShowEvent* event ) override;
    bool eventFilter( QObject* object, QEvent* event ) override;

  private slots:
    // Look for the selected tool and get its version
    void detect();
    void providerChanged();
    void modelChanged();
    void run();
    void stop();

    void detectionFinished();
    void readOutput();
    void runFinished( int exit_code, QProcess::ExitStatus status );
    void runError( QProcess::ProcessError error );
    void updateElapsedTime();

    void taskChanged();
    void inputChanged();
    void topicChanged();
    void scenarioChosen( int index );
    void extractionProgressed( int percent );
    void extractionFinished();
    void showDiagram();
    void showSteps();
    // Choose among the sequences already found, without searching them again
    void chooseAgain();
    // Look for the repetitions in the whole log, without AI
    void findLogRepetitions();
    // Look for the watchdogs, panics and deadlocks in the whole log, without AI
    void findFaults();

  private:
    // What is being done
    enum class Phase { Idle, Question, Keywords, Counting, Extraction, Search, Choice, Analysis };

    // What to do with the log
    enum class Task { Prompt, Scenario, TraceBack, Keywords };

    Task task() const;
    // Part of the log to use
    AiCli::Context input() const;
    // Get the lines to use for something else than a prompt. Returns false if it
    // is not possible, the user is then informed.
    bool readInput();

    AiCli::Provider provider() const;
    // Empty for the default model
    QString model() const;
    void loadModels();
    void updateState();
    void appendResult( const QString& text );
    void endRun( const QString& status );
    bool createWorkingDirectory();
    void startProcess( const QStringList& arguments, const QString& prompt );

    // Ask for the keywords, with what was wrong the first time
    void askKeywords( const QString& previous_error = QString() );
    void keywordsReceived();
    // Once we know how many lines each keyword finds, if we do
    void showKeywords();
    // The answer cannot be used: ask again, once
    void retry( const QString& error );

    // Scenario
    void loadScenarios();
    // Whether the list is about events
    bool usesEvents() const { return task() == Task::Keywords; }
    // What to ask for the scenario chosen, as only USB can be analysed as a scenario
    QString scenarioPrompt( bool with_question ) const;
    bool isUsbScenario() const;
    // Last scenario chosen in the list
    Scenario chosenScenario_;
    // The scenario is empty to trace it back from the log. If it has already been
    // searched in the same log, the user chooses among what was found, unless
    // search_again is set.
    void startScenario( const QString& scenario, bool search_again = false );
    void loadTopics();
    // Read the log, for a scenario or for the repetitions
    void startExtraction( std::shared_ptr<const LogData> log );
    void showRepetitions();
    void showFaults();
    // Ask the AI about a fault. Returns why it is not possible, if so.
    QString explainFault( const Fault& fault );
    // Ask the AI for the current phase, with what was wrong the first time
    void askScenario( const QString& previous_error = QString() );
    void answerReceived();
    // How the dialog has been opened
    enum class Chooser { AfterSearch, FromRun, FromButton };
    void chooseOccurrences( Chooser chooser );
    // Analyse those which are not yet, then show them
    void analyseSelected( const QList<int>& indexes );
    // Analyse the first one of the queue
    void analyseNext();
    // Make the finished ones available
    void updateAnalyses();
    void finishScenario( const UsbAnalysis::Result& result );
    void showWindow( bool diagram );

    TextProvider getSelection_;
    TextProvider getLogFile_;
    LogProvider getLog_;
    ResultsProvider getResults_;
    LinesProvider getLines_;

    QComboBox* providerBox_;
    QComboBox* modelBox_;
    QToolButton* detectButton_;
    QLabel* statusLabel_;
    QComboBox* taskBox_;
    QComboBox* inputBox_;
    // The input has been chosen by us, as the task needs one
    bool automaticInput_ = false;
    // Scenarios, or events if the task is about them
    QLabel* scenarioLabel_;
    ScenarioBox* scenarioBox_;
    bool eventsListed_ = false;
    QToolButton* sequencesButton_;
    QToolButton* diagramButton_;
    QToolButton* stepsButton_;
    QToolButton* repetitionsButton_;
    QToolButton* faultsButton_;
    // What the repetitions are about
    ScenarioBox* topicBox_;
    QList<RepetitionTopic> topics_;
    QToolButton* runButton_;
    QToolButton* stopButton_;
    QPlainTextEdit* promptEdit_;
    QPlainTextEdit* resultView_;

    // Path of the detected tool, empty if there is none
    QString executable_;
    bool detected_ = false;

    AiProcess detectProcess_;
    QTimer detectTimeout_;

    AiProcess runProcess_;
    Phase phase_ = Phase::Idle;
    bool stopRequested_ = false;
    bool outputReceived_ = false;
    std::unique_ptr<QTextDecoder> decoder_;
    // The tools are run from an empty directory
    std::unique_ptr<QTemporaryDir> workingDirectory_;
    QElapsedTimer elapsed_;
    QTimer elapsedTimer_;

    // Current search of repetitions, null if there is none. It is filled by the thread.
    std::shared_ptr<RepetitionReport> repetitionReport_;

    // Same for the faults
    std::shared_ptr<FaultReport> faultReport_;

    // Current request of keywords
    struct KeywordRequest {
        QString event;
        AiCli::Context context;
        QString logFile;
        QString selection;
    };
    KeywordRequest keywordRequest_;
    QList<Keyword> keywords_;
    std::unique_ptr<KeywordCounter> counter_;

    // Current scenario
    std::unique_ptr<UsbLogExtractor> extractor_;
    // Only use some lines of the log
    bool restricted_ = false;
    Lines inputLines_;
    std::shared_ptr<AnalysisReport> current_;
    QString answer_;
    bool retried_ = false;
    // Of the part of the log given to the AI
    QList<Repetition> repetitions_;

    // Last scenario found in the log
    struct Sequences {
        // Common to all the sequences, without any result
        std::shared_ptr<const AnalysisReport> base;
        // To know whether it would be the same search
        bool restricted;
        ChosenLines lines;
        qint64 fileSize;
        QDateTime fileDate;

        QList<UsbAnalysis::Occurrence> occurrences;
        // For each occurrence, without report if it is not analysed yet
        QList<SavedAnalysis> analyses;
    };
    std::shared_ptr<Sequences> sequences_;
    // Positions in the sequences: those chosen by the user, and those among them
    // which still have to be analysed (the first one is being analysed)
    QList<int> selected_;
    QList<int> queue_;

    // Displayed by the buttons
    QList<SavedAnalysis> analyses_;
};

#endif
