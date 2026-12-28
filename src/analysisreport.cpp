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


#include "analysisreport.h"

#include <algorithm>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QObject>
#include <QRegularExpression>
#include <QTemporaryDir>

#ifdef Q_OS_UNIX
#include <unistd.h>
#endif

#include "sequencediagram.h"

using UsbAnalysis::Interval;
using UsbAnalysis::Step;

namespace {
    QString k( const char* text ) { return QString::fromUtf8( text ); }

    QString laneTitle( const QString& id )
    {
        const UsbLane* lane = UsbLanes::find( id );
        return lane ? lane->layer + " / " + lane->title : id;
    }

    // Text in a cell of a Markdown table
    QString cell( const QString& text )
    {
        return QString( text ).replace( '\\', "\\\\" ).replace( '|', "\\|" )
            .replace( '<', "&lt;" );
    }

    // Number of a line, with a link if it is in the displayed log
    QString lineReference( const UsbTimeline& timeline, int index, bool links )
    {
        const UsbLogEntry& entry = timeline.entries[index];
        if ( entry.file > 0 )
            return ( QFileInfo( timeline.files[entry.file] ).fileName() + ":"
                    + QString::number( entry.line + 1 ) ).toHtmlEscaped();
        const QString number = "L" + QString::number( entry.line + 1 );
        return links ? QString( "<a href=\"line:%1\">%2</a>" ).arg( entry.line ).arg( number )
            : number;
    }

    const char* const STYLE =
        "body { font-family: 'Noto Sans KR', 'Malgun Gothic', sans-serif; "
        "color: #202428; background-color: #ffffff; }\n"
        "table { border-collapse: collapse; }\n"
        "th { background-color: #e6edf5; text-align: left; }\n"
        "th, td { border: 1px solid #c4cad0; padding: 4px; vertical-align: top; }\n"
        ".log { font-family: monospace; white-space: pre-wrap; overflow-wrap: anywhere; }\n";
    const char* const TABLE = "<table border=\"1\" cellspacing=\"0\" cellpadding=\"4\" "
        "width=\"100%\">\n<tr>";

    QString repetitionTitle( const UsbTimeline& timeline, const Repetition& repetition )
    {
        if ( repetition.kind == Repetition::Connection )
            return k( "USB 연결 끊김/재연결" );
        if ( repetition.kind == Repetition::Lines )
            return laneTitle( repetition.lane );

        // In the order of the events
        QStringList modules;
        for ( int index : repetition.cycles.first() ) {
            const QString title = laneTitle( timeline.entries[index].lane );
            if ( !modules.contains( title ) )
                modules << title;
        }
        return modules.join( k( " → " ) );
    }

    // Lines of a cycle in the table, all of them are below
    const int MAX_PATTERNS = 10;
    const int MAX_PATTERN_LENGTH = 120;

    QStringList cyclePatterns( const UsbTimeline& timeline, const Repetition& repetition )
    {
        const QList<int>& cycle = repetition.cycles.first();
        QStringList patterns;
        for ( int i = 0; i < qMin( MAX_PATTERNS, cycle.size() ); ++i ) {
            const UsbLogEntry& entry = timeline.entries[ cycle[i] ];
            const QString pattern = repetitionPattern( entry );
            // (the lines of logcat already start with the name of most of the modules)
            const UsbLane* lane = UsbLanes::find( entry.lane );
            const bool named = repetition.kind != Repetition::Modules || !lane
                || pattern.startsWith( lane->title );
            patterns << QString::number( i + 1 ) + ". "
                + ( named ? QString() : "[" + lane->title + "] " )
                + pattern.left( MAX_PATTERN_LENGTH )
                + ( pattern.length() > MAX_PATTERN_LENGTH ? "..." : "" );
        }
        if ( cycle.size() > MAX_PATTERNS )
            patterns << k( "외 %1줄" ).arg( cycle.size() - MAX_PATTERNS );
        return patterns;
    }

    const char* const GROUPS_TITLE = "추천 보기: 여러 모듈에 걸친 묶음";
    const char* const GROUPS_NOTE = "아래의 모듈별 반복 중에서 비슷한 횟수로, 거의 일정한 시간 차이를 두고 함께 "
        "일어난 것을 묶었습니다. 시각만 보고 추정한 것이므로 서로 관계없는 로그가 묶일 수도 있습니다.";

    QString memberNames( const RepetitionGroup& group )
    {
        QStringList names;
        for ( int member : group.members )
            names << "R" + QString::number( member + 1 );
        return names.join( ", " );
    }

    QString repetitionDelays( const Repetition& r )
    {
        return k( "평균 %1 (최소 %2, 최대 %3)" ).arg( durationText( r.mean ),
                durationText( r.min ), durationText( r.max ) );
    }

    QString omittedNote( int nb )
    {
        return k( "반복이 너무 많아 줄 수가 많은 것부터 표시했습니다. 표시하지 않은 반복: %1개" ).arg( nb );
    }

    // Number of links to the cycles
    const int MAX_CYCLES = 30;

    QString repetitionsToHtml( const UsbTimeline& timeline,
            const QList<Repetition>& repetitions, const QStringList& comments, bool links,
            const QString& prefix = "R" )
    {
        const bool commented = !comments.join( "" ).isEmpty();
        QString html = TABLE + QString( "<th>#</th><th>" ) + k( "모듈" ) + "</th><th>"
            + k( "줄 수" ) + "</th><th>" + k( "횟수" ) + "</th><th>" + k( "간격" )
            + "</th><th>" + k( "구간" ) + "</th><th width=\"50%\">" + k( "반복되는 줄" )
            + ( commented ? "</th><th>" + k( "AI 의견" ) : QString() ) + "</th></tr>\n";
        QString details;
        for ( int i = 0; i < repetitions.size(); ++i ) {
            const Repetition& r = repetitions[i];
            const QString id = prefix + QString::number( i + 1 );
            const QString title = repetitionTitle( timeline, r ).toHtmlEscaped();
            html += "<tr><td>" + id + "</td><td>" + title + "</td><td>"
                + k( "%1줄" ).arg( r.cycles.first().size() ) + "</td><td><b>" + k( "%1회" ).arg( r.count() ) + "</b></td><td>"
                + repetitionDelays( r ).replace( " (", "<br>(" ) + "</td><td>"
                + timeline.entries[r.first()].fullTime() + "<br>~ "
                + timeline.entries[r.last()].fullTime() + "</td><td>"
                + cyclePatterns( timeline, r ).join( "\n" ).toHtmlEscaped()
                    .replace( "\n", "<br>" )
                + ( commented ? "</td><td>" + comments.value( i ).toHtmlEscaped() : QString() )
                + "</td></tr>\n";

            details += "<h4>" + id + ". " + title
                + k( " - %1회" ).arg( r.count() ) + "</h4>\n";
            for ( int index : r.cycles.first() )
                details += lineReference( timeline, index, links ) + "\n<div class=\"log\">"
                    + timeline.entries[index].text.toHtmlEscaped() + "</div>\n";
            QStringList starts;
            for ( int cycle = 0; cycle < qMin( MAX_CYCLES, r.count() ); ++cycle )
                starts << lineReference( timeline, r.cycles[cycle].first(), links );
            if ( r.count() > MAX_CYCLES )
                starts << k( "외 %1회, 마지막 " ).arg( r.count() - MAX_CYCLES )
                    + lineReference( timeline, r.cycles.last().first(), links );
            details += "<p>" + k( "각 반복의 시작: " ) + starts.join( ", " ) + "</p>\n";
        }
        return html + "</table>\n<h4>" + k( "첫 번째 반복의 로그 원문" ) + "</h4>\n" + details;
    }

    QString expectedToMarkdown( const UsbTimeline& timeline,
            const QList<UsbAnalysis::ExpectedScenario>& scenarios )
    {
        if ( scenarios.isEmpty() )
            return QString();

        QString text = k( "## 예상 시나리오\n\n로그를 보고 AI가 추정한 것입니다.\n\n"
                "| # | 시나리오 | 확신도 | 이유 | 근거 로그 |\n|---|---|---|---|---|\n" );
        for ( int i = 0; i < scenarios.size(); ++i ) {
            QStringList lines;
            for ( int index : scenarios[i].entries )
                lines << lineReference( timeline, index, false );
            text += QString( "| %1 | " ).arg( i + 1 ) + cell( scenarios[i].title ) + " | "
                + scenarios[i].confidence + " | " + cell( scenarios[i].reason ) + " | "
                + lines.join( ", " ) + " |\n";
        }
        return text + "\n";
    }

    QString codeBlock( const UsbTimeline& timeline, const QList<int>& entries )
    {
        QString block;
        for ( int index : entries )
            block += timeline.entries[index].text + "\n";
        QString fence = "```";
        while ( block.contains( fence ) )
            fence += "`";
        return fence + "\n" + block + fence + "\n\n";
    }

    QString repetitionsToMarkdown( const UsbTimeline& timeline,
            const QList<Repetition>& repetitions, const QStringList& comments,
            const QString& prefix = "R" )
    {
        const bool commented = !comments.join( "" ).isEmpty();
        QString text = k( "| # | 모듈 | 줄 수 | 횟수 | 간격 | 처음 | 마지막 | 반복되는 줄 |" )
            + ( commented ? k( " AI 의견 |" ) : QString() )
            + "\n|---|---|---|---|---|---|---|---|" + ( commented ? "---|" : "" ) + "\n";
        QString logs;
        for ( int i = 0; i < repetitions.size(); ++i ) {
            const Repetition& r = repetitions[i];
            const QString id = prefix + QString::number( i + 1 );
            const QString title = repetitionTitle( timeline, r );
            text += "| " + id + " | " + cell( title ) + " | "
                + QString::number( r.cycles.first().size() ) + " | "
                + QString::number( r.count() ) + " | " + repetitionDelays( r ) + " | "
                + timeline.entries[r.first()].fullTime() + " | "
                + timeline.entries[r.last()].fullTime() + " | "
                + cell( cyclePatterns( timeline, r ).join( "\n" ) ).replace( "\n", "<br>" )
                + ( commented ? " | " + cell( comments.value( i ) ) : QString() ) + " |\n";
            logs += id + ". " + title
                + k( " (첫 번째 반복)\n\n" ) + codeBlock( timeline, r.cycles.first() );
        }
        return text + "\n" + logs;
    }

    // Write files in a new private directory. Returns its path, or an empty string
    // and sets the error.
    QString saveFiles( const QString& name, const QList<OutputFile>& files, QString* error )
    {
        // The temporary directory can be shared with other users
        QString parent = QDir::tempPath() + "/custom_glogg";
        QDir().mkpath( parent );
        const QFileInfo info( parent );
        bool usable = info.isDir() && !info.isSymLink() && info.isWritable();
    #ifdef Q_OS_UNIX
        usable = usable && info.ownerId() == ::getuid();
    #endif
        if ( usable )
            QFile::setPermissions( parent, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner );

        QString directory_name = QDateTime::currentDateTime().toString( "yyyyMMdd_HHmmss_" )
            + name.left( 40 ).trimmed();
        directory_name.replace( QRegularExpression( "[\\\\/:*?\"<>|\\s\\x00-\\x1f.]+" ), "_" );

        // (creates a directory only the user can access)
        QTemporaryDir directory( ( usable ? parent + "/" : parent + "_" )
                + directory_name + "_XXXXXX" );
        directory.setAutoRemove( false );
        if ( !directory.isValid() ) {
            *error = QObject::tr( "Cannot create a directory in %1" ).arg( QDir::tempPath() );
            return QString();
        }

        for ( const OutputFile& item : files ) {
            QFile file( directory.path() + "/" + item.name );
            if ( !file.open( QIODevice::WriteOnly )
                    || file.write( item.content ) != item.content.size() || !file.flush() ) {
                *error = QObject::tr( "Cannot write %1: %2" )
                    .arg( file.fileName(), file.errorString() );
                return QString();
            }
        }

        return directory.path();
    }
}

QString reportStyle() { return STYLE; }
QString reportTable() { return TABLE; }

QString saveReportFiles( const QString& name, const QList<OutputFile>& files, QString* error )
{
    return saveFiles( name, files, error );
}

QString durationText( double ms )
{
    return ms < 1000 ? QString::number( ms, 'f', 0 ) + " ms" :
        ms < 120000 ? QString::number( ms / 1000, 'f', 1 ) + k( "초" ) :
        QString::number( ms / 60000, 'f', 1 ) + k( "분" );
}

QString AnalysisReport::clockDescription() const
{
    int error = 0;
    bool converted = false;
    const LogClock::Anchor* best = nullptr;
    for ( const Step& step : result.steps ) {
        for ( int index : step.entries ) {
            const UsbLogEntry& entry = timeline.entries[index];
            if ( !entry.hasWallTime ) {
                const QString possible = entry.possibleTime();
                return ( entry.clockGroup() == 2 ?
                        k( "이전 부팅의 커널 로그이고 실제 시각이 적힌 줄이 가까이 없어 " ) :
                        k( "커널 시각을 시스템 로그 시각으로 환산할 기준점이 없어 " ) )
                    + k( "커널 시각을 그대로 표시했습니다." )
                    + ( possible.isEmpty() ? QString() :
                            k( " 실제 시각의 범위: %1." ).arg( possible ) );
            }
            if ( entry.clockGroup() == 2 )
                return k( "이전 부팅의 커널 로그이며, ≈는 커널 시각을 실제 시각으로 환산한 값입니다"
                        "(오차 약 %1 ms)." ).arg( entry.error );
            if ( entry.source != UsbLogEntry::Logcat ) {
                converted = true;
                error = qMax( error, entry.error );
                // (!@Sync is the most reliable)
                if ( entry.anchor >= 0 && ( !best
                            || ( timeline.anchors[entry.anchor].sync && !best->sync ) ) )
                    best = &timeline.anchors[entry.anchor];
            }
        }
    }
    if ( !converted )
        return k( "모든 시각은 시스템 로그(logcat)의 시각입니다." );

    QString text = k( "≈는 커널 시각을 시스템 로그(logcat) 시각으로 환산한 값입니다"
            "(오차 약 %1 ms)." ).arg( error );
    if ( best )
        text += k( " 기준점: 커널 %1 s ≈ %2 (%3)." )
            .arg( best->kernel, 0, 'f', 6 )
            .arg( QDateTime::fromMSecsSinceEpoch( static_cast<qint64>(
                            best->kernel * 1000 + best->offset ), Qt::UTC )
                    .toString( "MM-dd HH:mm:ss.zzz" ), best->source );
    return text;
}

QString AnalysisReport::scenarioText() const
{
    return scenario.isEmpty() ? k( "지정하지 않음 (로그에서 시퀀스 역추적)" ) : scenario;
}

QString AnalysisReport::otherFiles() const
{
    QStringList names;
    for ( const QString& file : timeline.files.mid( 1 ) )
        names << QFileInfo( file ).fileName();
    return names.join( ", " );
}

QString AnalysisReport::duration( const Interval& interval ) const
{
    const UsbLogEntry& from = timeline.entries[interval.from];
    const UsbLogEntry& to = timeline.entries[interval.to];
    // The difference between two times of the same clock is exact
    const bool exact = ( from.source == UsbLogEntry::Logcat )
        == ( to.source == UsbLogEntry::Logcat );
    const double ms = ( exact && from.source != UsbLogEntry::Logcat
            && qAbs( to.time() - from.time() ) < 60000 ) ?
        ( to.kernelTime - from.kernelTime ) * 1000 : to.time() - from.time();
    return ( exact ? QString() : k( "≈" ) ) + QString::number( ms, 'f', 0 ) + " ms";
}

QString AnalysisReport::toHtml( bool links ) const
{
    const auto line_text = [&]( int index ) {
        return lineReference( timeline, index, links );
    };

    QString html = "<!DOCTYPE html>\n<html lang=\"ko\"><head><meta charset=\"utf-8\"><title>"
        + name.toHtmlEscaped() + "</title><style>\n" + STYLE + "</style></head><body>\n";

    html += "<h2>" + name.toHtmlEscaped() + "</h2>\n<p>"
        + k( "시나리오: " ) + scenarioText().toHtmlEscaped() + "<br>"
        + k( "로그 파일: " ) + logFile.toHtmlEscaped() + "<br>"
        + ( input.isEmpty() ? QString() : k( "입력 데이터: " ) + input.toHtmlEscaped() + "<br>" )
        + ( otherFiles().isEmpty() ? QString() :
                k( "함께 사용한 로그: " ) + otherFiles().toHtmlEscaped() + "<br>" )
        + k( "구간: " ) + timeline.entries[occurrence.first].fullTime() + " ~ "
        + timeline.entries[occurrence.last].fullTime() + "<br>"
        + k( "분석 도구: " ) + tool.toHtmlEscaped() + "</p>\n";
    if ( !result.expected.isEmpty() ) {
        html += "<h3>" + k( "예상 시나리오" ) + "</h3><p>"
            + k( "로그를 보고 AI가 추정한 것입니다." ) + "</p>\n" + TABLE + "<th>#</th><th>"
            + k( "시나리오" ) + "</th><th>" + k( "확신도" ) + "</th><th>" + k( "이유" )
            + "</th><th>" + k( "근거 로그" ) + "</th></tr>\n";
        int rank = 0;
        for ( const auto& expected : result.expected ) {
            QStringList lines;
            for ( int index : expected.entries )
                lines << line_text( index );
            html += "<tr><td>" + QString::number( ++rank ) + "</td><td><b>"
                + expected.title.toHtmlEscaped() + "</b></td><td>" + expected.confidence
                + "</td><td>" + expected.reason.toHtmlEscaped() + "</td><td>"
                + lines.join( ", " ) + "</td></tr>\n";
        }
        html += "</table>\n";
    }

    html += "<h3>" + k( "요약" ) + "</h3><p>"
        + result.summary.toHtmlEscaped().replace( "\n", "<br>" ) + "</p>\n";

    const QString table = TABLE;
    html += "<h3>" + k( "로그 단계" ) + "</h3><p>"
        + clockDescription().toHtmlEscaped() + "</p>\n" + table
        + "<th>#</th><th>" + k( "시각" ) + "</th><th>Layer</th><th>"
        + k( "함수 / 이벤트" ) + "</th><th>" + k( "로그 원문" ) + "</th></tr>\n";
    int number = 0;
    for ( const Step& step : result.steps ) {
        QStringList logs;
        for ( int index : step.entries )
            logs << line_text( index ) + "\n<div class=\"log\">"
                + timeline.entries[index].text.toHtmlEscaped() + "</div>";
        html += "<tr><td>" + QString::number( ++number ) + "</td><td>"
            + timeline.entries[step.entries.first()].displayTime() + "</td><td>"
            + laneTitle( step.lane ).toHtmlEscaped() + "</td><td>"
            + ( step.function.isEmpty() ? QString() :
                    "<b>" + step.function.toHtmlEscaped() + "</b><br>" )
            + step.event.toHtmlEscaped()
            + ( step.repetition < 0 ? QString() : "<br>" + k( "(반복 R%1: %2회)" )
                    .arg( step.repetition + 1 )
                    .arg( result.repetitions[step.repetition].count() ) )
            + "</td><td>" + logs.join( "" ) + "</td></tr>\n";
    }
    html += "</table>\n";

    if ( !result.intervals.isEmpty() ) {
        html += "<h3>" + k( "구간별 소요 시간" ) + "</h3>\n" + table + "<th>"
            + k( "구간" ) + "</th><th>" + k( "시작" ) + "</th><th>" + k( "끝" )
            + "</th><th>" + k( "소요" ) + "</th></tr>\n";
        for ( const Interval& interval : result.intervals )
            html += "<tr><td>" + interval.label.toHtmlEscaped() + "</td><td>"
                + timeline.entries[interval.from].displayTime() + " "
                + line_text( interval.from ) + "</td><td>"
                + timeline.entries[interval.to].displayTime() + " "
                + line_text( interval.to ) + "</td><td>" + duration( interval )
                + "</td></tr>\n";
        html += "</table>\n";
    }

    if ( !result.repetitions.isEmpty() )
        html += "<h3>" + k( "반복 구간" ) + "</h3>\n" + repetitionsToHtml( timeline,
                result.repetitions, result.repetitionComments, links );

    if ( !result.unconfirmed.isEmpty() ) {
        html += "<h3>" + k( "로그로 확인하지 못한 것" ) + "</h3><ul>\n";
        for ( const QString& item : result.unconfirmed )
            html += "<li>" + item.toHtmlEscaped() + "</li>\n";
        html += "</ul>\n";
    }

    return html + "</body></html>\n";
}

QString AnalysisReport::toMarkdown() const
{
    QString text = "# " + name + "\n\n"
        + k( "- 시나리오: " ) + scenarioText().replace( "\n", " " ) + "\n"
        + k( "- 로그 파일: " ) + logFile + "\n"
        + ( input.isEmpty() ? QString() : k( "- 입력 데이터: " ) + input + "\n" )
        + ( otherFiles().isEmpty() ? QString() :
                k( "- 함께 사용한 로그: " ) + otherFiles() + "\n" )
        + k( "- 구간: " ) + timeline.entries[occurrence.first].fullTime() + " ~ "
        + timeline.entries[occurrence.last].fullTime() + "\n"
        + k( "- 분석 도구: " ) + tool + "\n\n"
        + expectedToMarkdown( timeline, result.expected )
        + k( "## 요약\n\n" ) + result.summary + "\n\n"
        + k( "## 시퀀스 다이어그램\n\n```mermaid\n" )
        + SequenceDiagram::toMermaid( timeline, result ) + "```\n\n"
        + k( "## 로그 단계\n\n" ) + clockDescription() + "\n\n"
        + k( "| # | 시각 | Layer | 함수 | 이벤트 |\n|---|---|---|---|---|\n" );

    // The original lines are in code blocks: a table would need to change them
    QString logs;
    int number = 0;
    for ( const Step& step : result.steps ) {
        const QString time = timeline.entries[step.entries.first()].displayTime();
        ++number;
        text += QString( "| %1 | " ).arg( number ) + time + " | "
            + cell( laneTitle( step.lane ) ) + " | " + cell( step.function ) + " | "
            + cell( step.event ) + " |\n";

        logs += QString( "%1. " ).arg( number ) + time + " " + laneTitle( step.lane )
            + "\n\n" + codeBlock( timeline, step.entries );
    }
    text += k( "\n### 로그 원문\n\n" ) + logs;

    if ( !result.intervals.isEmpty() ) {
        text += k( "## 구간별 소요 시간\n\n| 구간 | 시작 | 끝 | 소요 |\n|---|---|---|---|\n" );
        for ( const Interval& interval : result.intervals )
            text += "| " + cell( interval.label ) + " | "
                + timeline.entries[interval.from].displayTime() + " | "
                + timeline.entries[interval.to].displayTime() + " | "
                + duration( interval ) + " |\n";
        text += "\n";
    }

    if ( !result.repetitions.isEmpty() )
        text += k( "## 반복 구간\n\n" ) + repetitionsToMarkdown( timeline,
                result.repetitions, result.repetitionComments );

    if ( !result.unconfirmed.isEmpty() ) {
        text += k( "## 로그로 확인하지 못한 것\n\n" );
        for ( const QString& item : result.unconfirmed )
            text += "- " + item + "\n";
    }

    return text;
}

QString AnalysisReport::save( QString* error ) const
{
    return saveFiles( name, {
        { "sequence.svg", SequenceDiagram( timeline, occurrence, result ).toSvg() },
        { "sequence.mmd", SequenceDiagram::toMermaid( timeline, result ).toUtf8() },
        { "report.html", toHtml( false ).toUtf8() },
        { "report.md", toMarkdown().toUtf8() },
    }, error );
}

//
// RepetitionReport
//

void RepetitionReport::find( const UsbTimeline& log )
{
    timeline = log;
    repetitions.clear();
    for ( const Repetition& repetition : findRepetitions( timeline, 0,
                timeline.entries.size() - 1, topic.kind != RepetitionTopic::Custom ) )
        repetitions.prepend( repetition );
    // (what has no wall clock time is older)
    std::stable_sort( repetitions.begin(), repetitions.end(),
            [this]( const Repetition& a, const Repetition& b ) {
                return timeline.entries[a.first()].clockGroup()
                    < timeline.entries[b.first()].clockGroup(); } );
    nbOmitted = keepLargest( &repetitions, MAX_REPETITIONS );
    groups = findGroups( timeline, repetitions );
}

QString RepetitionReport::title() const
{
    return ( topic.kind == RepetitionTopic::All ? k( "전체" ) : topic.name )
        + k( " 로그 반복 구간" );
}

QList<RepetitionReport::Item> RepetitionReport::items() const
{
    QList<Item> result;
    const auto add = [&]( const Repetition& repetition, const QString& name ) {
        const auto period = [this]( int first, int last ) {
            return timeline.entries[first].fullTime() + " ~ "
                + timeline.entries[last].fullTime();
        };
        Item item = { repetitionTitle( timeline, repetition ), cyclePatterns( timeline, repetition ),
            repetition.count(), period( repetition.first(), repetition.last() ),
            { name, {}, {} }, {}, {}, {} };
        for ( const QList<int>& cycle : repetition.cycles ) {
            QList<qint64> lines;
            QList<OtherFileLine> others;
            for ( int index : cycle ) {
                const UsbLogEntry& entry = timeline.entries[index];
                if ( entry.file == 0 ) {
                    lines << entry.line;
                    continue;
                }
                const bool kernel = entry.source != UsbLogEntry::Logcat;
                const QString file = QFileInfo( timeline.files[entry.file] ).fileName();
                others << OtherFileLine{ file, entry.line, entry.text, { entry.hasWallTime, kernel,
                    entry.wallTime, kernel ? entry.kernelTime : -1,
                    entry.source == UsbLogEntry::LastKmsg } };
                if ( !item.otherFiles.contains( file ) )
                    item.otherFiles << file;
            }
            item.section.cycles << lines;
            item.section.others << others;
            item.cyclePeriods << period( cycle.first(), cycle.last() );
            item.cycleTexts << timeline.entries[cycle.first()].text;
        }
        result << item;
    };
    for ( int i = 0; i < groups.size(); ++i )
        add( groups[i].repetition, "G" + QString::number( i + 1 ) );
    for ( int i = 0; i < repetitions.size(); ++i )
        add( repetitions[i], "R" + QString::number( i + 1 ) );
    return result;
}

QString RepetitionReport::toHtml( bool links ) const
{
    QStringList names;
    for ( const QString& file : timeline.files.mid( 1 ) )
        names << QFileInfo( file ).fileName();

    QString groups_html;
    if ( !groups.isEmpty() ) {
        QList<Repetition> list;
        QStringList members;
        for ( const RepetitionGroup& group : groups ) {
            list << group.repetition;
            members << "G" + QString::number( list.size() ) + " = " + memberNames( group );
        }
        groups_html = "<h3>" + k( GROUPS_TITLE ) + "</h3>\n<p>" + k( GROUPS_NOTE ) + "<br>"
            + members.join( "<br>" ) + "</p>\n"
            + repetitionsToHtml( timeline, list, QStringList(), links, "G" )
            + "<h3>" + k( "모듈별 반복" ) + "</h3>\n";
    }

    return QString( "<!DOCTYPE html>\n<html lang=\"ko\"><head><meta charset=\"utf-8\"><title>" )
        + title().toHtmlEscaped() + "</title><style>\n" + STYLE + "</style></head><body>\n<h2>"
        + title().toHtmlEscaped() + "</h2>\n<p>" + k( "로그 파일: " )
        + timeline.files.value( 0 ).toHtmlEscaped() + "<br>"
        + ( input.isEmpty() ? QString() : k( "입력 데이터: " ) + input.toHtmlEscaped() + "<br>" )
        + ( names.isEmpty() ? QString() :
                k( "함께 사용한 로그: " ) + names.join( ", " ).toHtmlEscaped() + "<br>" )
        + k( "숫자만 다른 같은 로그가 같은 순서로 3회(한 줄이면 5회) 이상 이어진 구간입니다. "
                "AI 없이 계산한 결과이며, 최근 구간부터 표시합니다." )
        + ( nbOmitted == 0 ? QString() : "<br>" + omittedNote( nbOmitted ) ) + "</p>\n"
        + groups_html
        + repetitionsToHtml( timeline, repetitions, QStringList(), links )
        + "</body></html>\n";
}

QString RepetitionReport::toMarkdown() const
{
    QString groups_text;
    if ( !groups.isEmpty() ) {
        QList<Repetition> list;
        QString members;
        for ( const RepetitionGroup& group : groups ) {
            list << group.repetition;
            members += "- G" + QString::number( list.size() ) + " = " + memberNames( group ) + "\n";
        }
        groups_text = "## " + k( GROUPS_TITLE ) + "\n\n" + k( GROUPS_NOTE ) + "\n\n"
            + members + "\n" + repetitionsToMarkdown( timeline, list, QStringList(), "G" )
            + k( "## 모듈별 반복\n\n" );
    }

    return "# " + title() + k( "\n\n- 로그 파일: " ) + timeline.files.value( 0 ) + "\n"
        + ( input.isEmpty() ? QString() : k( "- 입력 데이터: " ) + input + "\n" )
        + ( nbOmitted == 0 ? QString() : "- " + omittedNote( nbOmitted ) + "\n" ) + "\n"
        + groups_text + repetitionsToMarkdown( timeline, repetitions, QStringList() );
}

QString RepetitionReport::save( QString* error ) const
{
    return saveFiles( "repetitions_" + topic.name, {
        { "repetitions.html", toHtml( false ).toUtf8() },
        { "repetitions.md", toMarkdown().toUtf8() },
    }, error );
}
