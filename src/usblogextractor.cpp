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


#include "usblogextractor.h"

#include <algorithm>

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QTimeZone>

#include "data/logdata.h"
#include "gzip.h"
#include "log.h"

//
// Lanes
//

namespace {
const char* const SCREEN_LOCK = "keyguard";
}

namespace UsbLanes {

const QList<UsbLane>& all()
{
    static const QString driver = QStringLiteral( "Driver" );
    static const QString native = QStringLiteral( "Native" );
    static const QString hal = QStringLiteral( "USB HAL" );
    static const QString framework = QStringLiteral( "USB Framework" );
    static const QString app = QStringLiteral( "App" );

    static const QList<UsbLane> lanes = {
        { "port", "Port driver (ccic / typec)", driver },
        { "usb_notify", "usb_notify", driver },
        { "udc", "UDC (dwc3)", driver },
        { "configfs", "configfs (composite / android_work)", driver },
        { "battery", "sec_battery / charger", driver },
        { "host", "Host controller (xHCI / hub)", driver },
        { "kernel", "Kernel (others)", driver },
        { "init", "init", native },
        { "adbd", "adbd", native },
        { "hal", "USB HAL", hal },
        { "gadget_hal", "USB Gadget HAL", hal },
        { "port_manager", "UsbPortManager", framework },
        { "usb_service", "UsbService", framework },
        { "device_manager", "UsbDeviceManager", framework },
        { "host_manager", "UsbHostManager", framework },
        { "restrictor", "UsbHostRestrictor", framework },
        { "usb_ui", "UsbUI", framework },
        { "adb_service", "AdbService", framework },
        { "adb_debugging", "AdbDebuggingManager", framework },
        { SCREEN_LOCK, "Keyguard (screen lock)", app },
        { "mtp", "MtpService", app },
        { "app", "App / others", app },
    };

    return lanes;
}

const UsbLane* find( const QString& id )
{
    for ( const UsbLane& lane : all() )
        if ( lane.id == id )
            return &lane;

    return nullptr;
}

const QStringList& mandatory()
{
    static const QStringList lanes = { "port", "udc", "configfs", "hal",
        "port_manager", "usb_service", "device_manager" };
    return lanes;
}

}

namespace {

// Lane for a logcat line, empty if it is not related to USB
QString laneFromLogcat( const QString& tag, const QString& message )
{
    static const QHash<QString, QString> tags = {
        { "UsbPortManager", "port_manager" },
        { "UsbService", "usb_service" },
        { "UsbDeviceManager", "device_manager" },
        { "UsbHostManager", "host_manager" },
        { "UsbHostRestrictor", "restrictor" },
        { "UsbUI", "usb_ui" },
        { "AdbService", "adb_service" },
        { "AdbSettingsObserver", "adb_service" },
        { "AdbDebuggingManager", "adb_debugging" },
        { "adbd", "adbd" },
    };

    const auto known = tags.find( tag );
    if ( known != tags.end() )
        return *known;

    if ( tag.contains( "hardware.usb.gadget", Qt::CaseInsensitive )
            || tag.contains( "UsbGadget" ) )
        return "gadget_hal";
    if ( tag.contains( "hardware.usb", Qt::CaseInsensitive ) )
        return "hal";
    // Only prints counters
    if ( tag == "UsbStatsMonitor" )
        return QString();
    if ( tag.startsWith( "Mtp" ) )
        return "mtp";
    if ( tag.startsWith( "Usb" ) || tag.startsWith( "USB" ) || tag.startsWith( "usb" ) )
        return "app";

    static const QRegularExpression usb_message(
            "sys\\.usb\\.|android_usb|USB_STATE|ACTION_USB|hardware\\.usb\\." );
    if ( usb_message.match( message ).hasMatch() )
        return tag == "init" ? "init" : "app";

    return QString();
}

// Whether the lock of the screen is displayed or removed
bool isScreenLock( const QString& tag, const QString& message )
{
    return tag == "wm_set_keyguard_shown" || message.startsWith( "keyguardGoingAway d0" )
        || ( tag == "KeyguardServiceDelegate" && message.startsWith( "onShowingStateChanged" ) );
}

// Lane for a message of the kernel, empty if it is not related to USB
QString laneFromKernel( const QString& message )
{
    struct Rule { QRegularExpression regexp; const char* lane; };

    const auto rule = []( const char* pattern, const char* lane ) {
        return Rule{ QRegularExpression( pattern,
                QRegularExpression::CaseInsensitiveOption ), lane };
    };

    // The first match is used. An empty lane is for noise: gauges, periodic
    // status, power management...
    static const QList<Rule> rules = {
        rule( "^PM: |active_count\\(|_(suspend|resume)\\b.*(\\+\\+|bypass|--)$"
              "|max\\w*_fg_|fuelgauge|max17333|\\[MAX\\d+\\]", "" ),
        rule( "^init: .*(usb|adbd|mtp)", "init" ),
        rule( "usb_notify|send_otg_notify|usb_d_(suspended|unconfigured|configured)"
              "|vbus (blocking|enabling)|disable_all_notify", "usb_notify" ),
        rule( "set_vbus_current|sec_bat\\w*(cable|usb_conn_check|current_event)"
              "|sec-battery.*cable|(chg|charger|sec_bat).*(cable_type|usb)", "battery" ),
        rule( "xhci|usb \\d+-\\d|\\bhub \\d|usb-storage|usbhid", "host" ),
        rule( "android_work|configfs|ss_monitor|usb_configuration_name|GET_DES|SET_CON"
              "|read (descriptors|strings)|\\bffs|f_(mtp|fs|ncm|rndis|acm)\\b"
              "|usb_gadget|composite", "configfs" ),
        rule( "dwc3|\\bUDC\\b|CONNDONE|VBUS_(SESSION|PULLUP)|ssusb", "udc" ),
        rule( "ccic|usbc|typec|ucsi|manager notify|pdic|\\bmuic\\b.*(attach|detach)"
              "|function state|usbpd|vbus_power", "port" ),
    };

    for ( const Rule& r : rules )
        if ( r.regexp.match( message ).hasMatch() )
            return r.lane;

    return QString();
}

QString laneFromUsbLog( const QString& group, const QString& message )
{
    if ( group == "CCIC EVENT" )
        return "port";
    if ( group == "USB_MODE" )
        return "configfs";
    if ( group == "USB STATE" )
        return ( message.startsWith( "GET_" ) || message.startsWith( "SET_" ) ) ?
            "configfs" : "udc";
    if ( group == "USB EVENT" )
        return "usb_notify";
    if ( group == "PORT" )
        return "host";

    return QString();
}

// Name of what prints a message of the kernel: the kernel does not say it, but most of
// the messages start with the name of a function or of a driver.
QString kernelModule( const QString& message )
{
    static const QRegularExpression first_word( "[A-Za-z][\\w-]*" );
    const auto match = first_word.match( message.left( 80 ) );
    if ( !match.hasMatch() )
        return "others";

    // The functions of a driver have the same prefix: the name of a chip (max77705_), or
    // two words (sec_bat_)
    QStringList words = match.captured().split( '_' );
    words.removeAll( QString() );
    const bool chip = words.first().contains( QRegularExpression( "\\d" ) );
    return ( chip ? words.mid( 0, 1 ) : words.mid( 0, 2 ) ).join( '_' );
}

// Returns whether the key is new
bool addTo( QSet<QString>* set, const QString& key )
{
    const int size = set->size();
    set->insert( key );
    return set->size() > size;
}

}

int UsbLogEntry::clockGroup() const
{
    return source == LastKmsg ? 2 : hasWallTime ? 0 : 1;
}

QString UsbLogEntry::displayTime( bool with_date ) const
{
    if ( !hasWallTime )
        return QString( "[%1]" ).arg( kernelTime, 0, 'f', 6 );

    return ( source == Logcat ? "" : QString::fromUtf8( "≈" ) )
        + QDateTime::fromMSecsSinceEpoch( wallTime, Qt::UTC ).toString(
                with_date ? "MM-dd HH:mm:ss.zzz" : "HH:mm:ss.zzz" );
}

QString UsbLogEntry::possibleTime() const
{
    if ( hasWallTime || latest < 0 )
        return QString();
    const auto text = []( qint64 wall ) {
        return QDateTime::fromMSecsSinceEpoch( wall, Qt::UTC ).toString( "MM-dd HH:mm" ); };
    // (rounded up)
    return ( earliest < 0 ? QString() : text( earliest ) + " " ) + "~ " + text( latest + 59999 );
}

QString UsbLogEntry::fullTime() const
{
    const QString possible = possibleTime();
    return displayTime( true ) + ( possible.isEmpty() ? QString() : " (" + possible + ")" );
}

//
// ChosenLines
//

void ChosenLines::add( const QString& file, qint64 line, const QString& repetition )
{
    lines[file].push_back( line );
    if ( !repetition.isEmpty() )
        repetitions[file].insert( line, repetition );
}

void ChosenLines::sort()
{
    for ( std::vector<qint64>& file_lines : lines )
        std::sort( file_lines.begin(), file_lines.end() );
}

int ChosenLines::size() const
{
    size_t size = 0;
    for ( const std::vector<qint64>& file_lines : lines )
        size += file_lines.size();
    return static_cast<int>( size );
}

//
// UsbLogParser
//

UsbLogParser::UsbLogParser( int year, const QString& file )
    : UsbLogParser( QDate( year, 12, 24 ), file )
{
}

UsbLogParser::UsbLogParser( const QDate& capture, const QString& file ) : files_( file )
{
    lineClock_.setCaptureDate( capture );
}

void UsbLogParser::setLines( const ChosenLines& lines, bool keep_all )
{
    restricted_ = true;
    keepAll_ = keep_all;
    chosen_ = lines;
    wanted_ = chosen_.lines.value( QString() );
}

bool UsbLogParser::isWanted( qint64 line ) const
{
    return !restricted_ || std::binary_search( wanted_.begin(), wanted_.end(), line );
}

void UsbLogParser::setTopic( const QRegularExpression& topic )
{
    hasTopic_ = true;
    topic_ = topic;
}

QString UsbLogParser::topicLane( const char* source, const QString& module,
        const QString& message ) const
{
    if ( !topic_.pattern().isEmpty() && !topic_.match( module ).hasMatch()
            && !topic_.match( message ).hasMatch() )
        return QString();
    return QLatin1String( source ) + " / " + ( module.isEmpty() ? QString( "others" ) : module );
}

void UsbLogParser::startFile( const QString& file )
{
    files_ << file;
    wanted_ = chosen_.lines.value( QFileInfo( file ).fileName() );
    section_ = Section::Any;
    usbLogGroup_.clear();
    fileWall_ = -1;
}

UsbLogParser::Section UsbLogParser::sectionFromTitle( const QString& title )
{
    if ( title.contains( "was the duration of" ) )
        return Section::Ignored;
    if ( title.contains( "/proc/usblog" ) )
        return Section::UsbLog;
    if ( title.contains( "/proc/last_kmsg" ) || title.startsWith( "LAST KMSG" ) )
        return Section::LastKmsg;
    if ( title.contains( "/proc/ap_klog" ) || title.contains( "(dmesg" ) )
        return Section::Kernel;
    // Power management (each suspend) and touch screen
    if ( title.contains( "/proc/sec_pm_log/power_log" ) || title.contains( "/proc/tsp_msg" ) )
        return Section::KernelTimes;
    // (the radio buffer only contains false positives, LAST LOGCAT is about
    // the previous boot, and -S only prints statistics)
    if ( title.contains( "(logcat" ) && !title.contains( " -S " ) )
        return ( title.contains( "-b radio" ) || title.contains( "-b stats" )
                || title.contains( " -L " ) ) ? Section::OtherLogcat : Section::Logcat;

    return Section::Ignored;
}

void UsbLogParser::setSection( qint64 line, Section section )
{
    section_ = section;
    // (the other files are not displayed)
    if ( files_.size() == 1 )
        lineClock_.addSection( line, section == Section::LastKmsg ? LineClock::Previous :
                section == Section::Kernel || section == Section::UsbLog
                        || section == Section::KernelTimes ?
                    LineClock::Current : LineClock::Unknown );
}

void UsbLogParser::addLine( qint64 line, const QString& text )
{
    if ( text.startsWith( "------ " ) && text.trimmed().endsWith( " ------" ) ) {
        setSection( line, sectionFromTitle( text.mid( 7 ) ) );
        usbLogGroup_.clear();
        return;
    }

    if ( text.startsWith( "== dumpstate: " ) ) {
        dumpState_ = true;
        const QDate date = QDate::fromString( text.mid( 14, 10 ), "yyyy-MM-dd" );
        if ( date.isValid() )
            lineClock_.setCaptureDate( date );
        dumpTime_ = QDateTime( date, QTime::fromString( text.mid( 25, 8 ), "HH:mm:ss" ), Qt::UTC );
    }
    else if ( dumpState_ && text.startsWith( "Uptime: up " ) ) {
        // It includes the time during which the device was suspended
        static const QRegularExpression part( "(\\d+) (week|day|hour|minute)" );
        qint64 uptime = 0;
        for ( auto i = part.globalMatch( text.section( "load average", 0, 0 ) ); i.hasNext(); ) {
            const auto match = i.next();
            const QString unit = match.captured( 2 );
            uptime += match.captured( 1 ).toLongLong() * 60000 * ( unit == "minute" ? 1 :
                    unit == "hour" ? 60 : unit == "day" ? 24 * 60 : 7 * 24 * 60 );
        }
        if ( dumpTime_.isValid() && uptime > 0 )
            clock_.setKernelStart( dumpTime_.toMSecsSinceEpoch() - uptime, 60000 );
    }
    else if ( text.startsWith( "[persist.sys.timezone]: [" ) ) {
        const QTimeZone zone( text.section( '[', 2 ).section( ']', 0, 0 ).toLatin1() );
        if ( zone.isValid() )
            clock_.setZone( zone.offsetFromUtc( dumpTime_.isValid() ? dumpTime_ :
                        QDateTime::currentDateTimeUtc() ) * 1000LL );
    }

    switch ( section_ ) {
        case Section::Ignored:
            break;
        case Section::Any:
            // Not a dumpState (or not yet)
            if ( text.startsWith( '[' ) || text.startsWith( '<' ) )
                addKernel( line, text, UsbLogEntry::Kernel );
            else
                addLogcat( line, text );
            break;
        case Section::Logcat:
            addLogcat( line, text );
            break;
        case Section::OtherLogcat:
            // The user has chosen this line
            if ( restricted_ && isWanted( line ) )
                addLogcat( line, text, false );
            break;
        case Section::Kernel:
            addKernel( line, text, UsbLogEntry::Kernel );
            break;
        case Section::KernelTimes: {
            // (its lines are not in order)
            static const QRegularExpression regexp( "^\\[\\s*(\\d+\\.\\d{6})\\]\\s*(.*)$" );
            if ( text.contains( "soc: " ) || text.contains( "sec_input_" ) ) {
                const auto match = regexp.match( text );
                if ( match.hasMatch() )
                    addKernelTime( &clock_, match.captured( 1 ).toDouble(), match.captured( 2 ) );
            }
            break;
        }
        case Section::LastKmsg:
            addKernel( line, text, UsbLogEntry::LastKmsg );
            break;
        case Section::UsbLog:
            addUsbLog( line, text );
            break;
    }
}

void UsbLogParser::addLogcat( qint64 line, const QString& text, bool use_for_clock )
{
    // In sfslog. It has no time, so it is after the last line of this file.
    if ( text.startsWith( "=====" ) && text.contains( "Booting up" ) ) {
        clock_.setBoot( fileWall_ );
        return;
    }

    // threadtime format, with an optional year and uid
    static const QRegularExpression regexp(
            "^(?:(\\d{4})-)?(\\d\\d)-(\\d\\d) (\\d\\d:\\d\\d:\\d\\d\\.\\d{3})\\d*\\s+"
            "(?:\\S+\\s+)?\\d+\\s+(\\d+)\\s+[VDIWEFS]\\s+(.*?)\\s*: (.*)$" );
    // sfslog: 26-12-25 (GMT+09:00) 22:47:37.769 8248 D Tag: message
    static const QRegularExpression saved_regexp(
            "^(\\d\\d)-(\\d\\d)-(\\d\\d) \\(GMT[^)]*\\) (\\d\\d:\\d\\d:\\d\\d\\.\\d{3})\\s+"
            "(\\d+)\\s+[VDIWEFS]\\s+(.*?)\\s*: (.*)$" );

    auto match = regexp.match( text );
    const bool saved = !match.hasMatch();
    if ( saved )
        match = saved_regexp.match( text );
    if ( !match.hasMatch() )
        return;

    // (the year is ignored so that all times are consistent)
    const qint64 wall = lineClock_.toWall( match.captured( 2 ).toInt(),
            match.captured( 3 ).toInt(), match.captured( 4 ) );
    if ( use_for_clock ) {
        lastWall_ = qMax( lastWall_, wall );
        fileWall_ = wall;
    }

    const QString message = match.captured( 7 );
    QString lane = laneFromLogcat( match.captured( 6 ), message );
    const bool usb = !lane.isEmpty();
    if ( hasTopic_ )
        lane = isWanted( line ) ? topicLane( "Logcat", match.captured( 6 ), message ) : QString();
    else if ( !usb && screenLock_ && isScreenLock( match.captured( 6 ), message ) )
        lane = SCREEN_LOCK;
    else if ( lane.isEmpty() && keepAll_ && isWanted( line ) )
        lane = "app";
    if ( lane.isEmpty() && !usb )
        return;

    // The same message can be in several sections or files
    const QString key = QString::number( wall ) + " " + match.captured( 5 ) + " "
        + match.captured( 6 ) + ":" + message;
    if ( use_for_clock && usb && addTo( &seen_, key ) ) {
        static const QRegularExpression state( "USB UEVENT: .*\\bUSB_STATE=(\\w+)" );
        const auto state_match = state.match( message );
        if ( state_match.hasMatch() )
            clock_.addWallState( wall, state_match.captured( 1 ) );
    }
    if ( lane.isEmpty() || !isWanted( line ) || !addTo( &kept_, key ) )
        return;

    entries_ << UsbLogEntry{ files_.size() - 1, line, text, UsbLogEntry::Logcat, lane, 0, true, wall, 0,
        match.captured( 6 ) + ": " + message };
}

void UsbLogParser::addKernel( qint64 line, const QString& text,
        UsbLogEntry::Source source )
{
    // The time is followed by the context, whose format depends on the kernel
    static const QRegularExpression regexp(
            "^(?:<\\d+>)?\\[\\s*(\\d+\\.\\d{6})\\]\\w?\\s*"
            "(?:\\[\\s*[TC]\\d+\\]|\\[\\d+:[^\\]]*:\\s*\\d+\\])?\\s*(.*)$" );

    const auto match = regexp.match( text );
    if ( !match.hasMatch() )
        return;

    const double time = match.captured( 1 ).toDouble();
    const QString message = match.captured( 2 );

    LogClock* const clock = ( source == UsbLogEntry::Kernel ) ? &clock_ : &previousClock_;
    clock->addLine( time );
    if ( message.startsWith( "Timekeeping suspended for " ) )
        clock->addStop( time, message.section( ' ', 3, 3 ).toDouble() * 1000 );
    else if ( message.startsWith( "PM: suspend e" ) )
        clock->addSuspend( time );
    addKernelTime( clock, time, message );

    QString lane = laneFromKernel( message );
    const bool usb = !lane.isEmpty();
    if ( hasTopic_ )
        lane = isWanted( line ) ? topicLane( "Kernel", kernelModule( message ), message ) : QString();
    else if ( lane.isEmpty() && keepAll_ && isWanted( line ) )
        lane = "kernel";
    if ( lane.isEmpty() && !usb )
        return;

    // The same message can be in both dmesg and ap_klog
    const QString key = match.captured( 1 ) + message;
    if ( usb && addTo( &seen_, key ) && source == UsbLogEntry::Kernel ) {
        static const QRegularExpression state( "sent uevent USB_STATE=(\\w+)" );
        const auto state_match = state.match( message );
        if ( state_match.hasMatch() )
            clock_.addKernelState( time, state_match.captured( 1 ), true );
    }
    if ( lane.isEmpty() || !isWanted( line ) || !addTo( &kept_, key ) )
        return;

    entries_ << UsbLogEntry{ files_.size() - 1, line, text, source, lane, time, false, 0, 0,
        message };
}

// Look for a wall clock time written in the kernel log
void UsbLogParser::addKernelTime( LogClock* clock, double time, const QString& message )
{
    if ( message.startsWith( "!@Sync" ) ) {
        // Local time
        static const QRegularExpression sync( "\\[\\d{4}-(\\d\\d)-(\\d\\d) "
                "(\\d\\d:\\d\\d:\\d\\d\\.\\d{3})\\]\\s*$" );
        const auto match = sync.match( message );
        if ( match.hasMatch() )
            clock->addSync( time, lineClock_.toWall( match.captured( 1 ).toInt(),
                        match.captured( 2 ).toInt(), match.captured( 3 ) ) );
    }
    else if ( message.startsWith( "PM: suspend" ) || message.startsWith( "soc: " )
            || message.contains( "able_device " ) ) {
        // The nanoseconds are not always padded with zeros: .76049 can be 76 us
        static const QRegularExpression utc( "(?:^PM: suspend (?:entry|exit) "
                "|^soc: (?:suspend|resume)\\(|\\bsec_input_(?:en|dis)able_device )"
                "(\\d{4}-\\d\\d-\\d\\d) (\\d\\d:\\d\\d:\\d\\d)\\.(\\d{1,9})(?: UTC|\\))" );
        const auto match = utc.match( message );
        if ( match.hasMatch() )
            utcTimes_ << UtcTime{ clock, time,
                QDate::fromString( match.captured( 1 ), "yyyy-MM-dd" ), match.captured( 2 ),
                match.captured( 3 ).toInt() / 1000000 };
    }
}

void UsbLogParser::addUtcTimes()
{
    // The clock can be wrong when the device starts, until it gets the time from the
    // network: ignore what is much older than the others.
    QDate last;
    for ( const UtcTime& utc : utcTimes_ )
        if ( utc.date.isValid() && ( !last.isValid() || utc.date > last ) )
            last = utc.date;
    for ( const UtcTime& utc : utcTimes_ )
        if ( utc.date.isValid() && utc.date.daysTo( last ) < 300 )
            utc.clock->addUtc( utc.kernel, lineClock_.toWall( utc.date.month(), utc.date.day(),
                        utc.time + QString( ".%1" ).arg( utc.ms, 3, 10, QChar( '0' ) ) ), 10 );
}

void UsbLogParser::addUsbLog( qint64 line, const QString& text )
{
    static const QRegularExpression group( "^usblog ([^:]+):" );
    static const QRegularExpression sync( "^time sync: \\[(\\d\\d)-(\\d\\d) "
            "(\\d\\d:\\d\\d:\\d\\d)\\]\\[\\s*(\\d+\\.\\d+)\\]" );
    static const QRegularExpression regexp( "^\\[\\s*(\\d+\\.\\d{6})\\]\\s*(.*)$" );

    const auto match = regexp.match( text );
    if ( !match.hasMatch() ) {
        const auto group_match = group.match( text );
        if ( group_match.hasMatch() )
            usbLogGroup_ = group_match.captured( 1 );

        const auto sync_match = sync.match( text );
        if ( sync_match.hasMatch() )
            clock_.addUtc( sync_match.captured( 4 ).toDouble(),
                    lineClock_.toWall( sync_match.captured( 1 ).toInt(),
                        sync_match.captured( 2 ).toInt(),
                        sync_match.captured( 3 ) + ".000" ), 1000 );
        return;
    }

    const double time = match.captured( 1 ).toDouble();
    const QString message = match.captured( 2 );
    QString lane = laneFromUsbLog( usbLogGroup_, message );
    const bool usb = !lane.isEmpty();
    if ( hasTopic_ )
        lane = isWanted( line ) ? topicLane( "usblog", usbLogGroup_, message ) : QString();
    else if ( lane.isEmpty() && keepAll_ && isWanted( line ) )
        lane = "kernel";
    if ( lane.isEmpty() && !usb )
        return;

    if ( message.startsWith( "GET_DES" ) )
        clock_.addKernelState( time, "CONNECTED", false );
    else if ( message.startsWith( "SET_CON" ) )
        clock_.addKernelState( time, "CONFIGURED", false );
    if ( lane.isEmpty() || !isWanted( line ) )
        return;

    entries_ << UsbLogEntry{ files_.size() - 1, line, text, UsbLogEntry::UsbLog, lane, time, false, 0, 0,
        message };
}

UsbTimeline UsbLogParser::finish( const std::atomic<bool>* interrupted )
{
    addUtcTimes();
    clock_.setLastWall( lastWall_ );
    if ( hasDefaultZone_ ) {
        clock_.setDefaultZone( defaultZone_ );
        previousClock_.setDefaultZone( defaultZone_ );
    }
    clock_.build( interrupted );
    if ( clock_.hasZone() )
        previousClock_.setZone( clock_.zone() );
    previousClock_.build( interrupted );
    if ( interrupted && *interrupted )
        return UsbTimeline();
    lineClock_.setKernelClocks( clock_, previousClock_ );

    // (they mean nothing alone)
    if ( std::all_of( entries_.begin(), entries_.end(),
                []( const UsbLogEntry& entry ) { return entry.lane == SCREEN_LOCK; } ) )
        entries_.clear();

    for ( UsbLogEntry& entry : entries_ ) {
        if ( !chosen_.repetitions.isEmpty() )
            entry.repetition = chosen_.repetitions.value( entry.file == 0 ? QString() :
                    QFileInfo( files_[entry.file] ).fileName() ).value( entry.line );
        if ( entry.source != UsbLogEntry::Logcat ) {
            // (the previous boot has another clock)
            const LogClock& clock = ( entry.source == UsbLogEntry::LastKmsg ) ?
                previousClock_ : clock_;
            const auto conversion = clock.convert( entry.kernelTime );
            entry.hasWallTime = conversion.valid;
            entry.wallTime = conversion.wall;
            entry.error = conversion.error;
            if ( entry.source != UsbLogEntry::LastKmsg )
                entry.anchor = conversion.anchor;
            const auto range = clock.range( entry.kernelTime );
            if ( !conversion.valid && range.valid ) {
                entry.earliest = range.from;
                entry.latest = range.to;
            }
            else if ( !conversion.valid && entry.source == UsbLogEntry::LastKmsg ) {
                entry.latest = clock_.kernelStart();
            }
        }
    }

    std::stable_sort( entries_.begin(), entries_.end(),
            []( const UsbLogEntry& a, const UsbLogEntry& b ) {
                return a.clockGroup() != b.clockGroup() ?
                    a.clockGroup() < b.clockGroup() : a.time() < b.time();
            } );

    UsbTimeline timeline;
    timeline.files = files_;
    timeline.entries = entries_;
    timeline.anchors = clock_.anchors();
    timeline.clock = lineClock_;

    return timeline;
}

//
// UsbLogExtractor
//

UsbLogExtractor::UsbLogExtractor( std::shared_ptr<const LogData> log_data,
        const QString& file_name )
    : logData_( log_data ), fileName_( file_name ), interrupted_( false )
{
}

UsbLogExtractor::~UsbLogExtractor()
{
    interrupt();
    wait();
}

void UsbLogExtractor::setLines( const ChosenLines& lines )
{
    restricted_ = true;
    lines_ = lines;
}

void UsbLogExtractor::setTopic( const QRegularExpression& topic )
{
    hasTopic_ = true;
    topic_ = topic;
}

void UsbLogExtractor::run()
{
    extract();
}

void UsbLogExtractor::extract()
{
    static const int CHUNK = 5000;

    const qint64 nb_lines = logData_->getNbLine();
    UsbLogParser parser( QFileInfo( fileName_ ).lastModified().date(), fileName_ );
    // Better than nothing, the log is often from a device of the same country
    parser.setDefaultZone( QDateTime( QFileInfo( fileName_ ).lastModified() ).offsetFromUtc()
            * 1000LL );
    if ( restricted_ )
        parser.setLines( lines_, lines_.size() <= MAX_KEPT_LINES );
    if ( hasTopic_ )
        parser.setTopic( topic_ );
    if ( screenLock_ )
        parser.keepScreenLock();

    for ( qint64 first = 0; first < nb_lines && !interrupted_; first += CHUNK ) {
        emit progressed( static_cast<int>( first * 100 / nb_lines ) );

        const QStringList lines = logData_->getLines( first,
                static_cast<int>( qMin<qint64>( CHUNK, nb_lines - first ) ) );
        qint64 line = first;
        for ( QString text : lines ) {
            // Part of the end of line on Windows
            if ( text.endsWith( '\r' ) )
                text.chop( 1 );
            if ( lineReader_ )
                lineReader_( line, text );
            parser.addLine( line++, text );
        }
    }

    if ( !interrupted_ && parser.isDumpState() )
        addSavedLogs( &parser );

    if ( !interrupted_ )
        timeline_ = parser.finish( &interrupted_ );
    if ( !interrupted_ && nextStep_ ) {
        emit progressed( 100 );
        nextStep_( timeline_ );
    }
}

void UsbLogExtractor::addSavedLogs( UsbLogParser* parser )
{
    static const int MAX_SIZE = 200 * 1024 * 1024;

    const QDir directory = QFileInfo( fileName_ ).absoluteDir();
    for ( const QString& name : directory.entryList( { "sfslog.*" }, QDir::Files, QDir::Name ) ) {
        const QString path = directory.filePath( name );
        const bool compressed = name.endsWith( ".gz" );
        // It could have been decompressed by the user
        if ( interrupted_ || path == QFileInfo( fileName_ ).absoluteFilePath()
                || ( compressed && directory.exists( name.left( name.size() - 3 ) ) ) )
            continue;

        QFile file( path );
        if ( file.size() > MAX_SIZE || !file.open( QIODevice::ReadOnly ) )
            continue;
        QByteArray content = file.readAll();
        if ( compressed ) {
            const QByteArray data = content;
            if ( !gunzip( data, MAX_SIZE, &content ) ) {
                LOG(logWARNING) << "Cannot decompress " << path.toStdString();
                continue;
            }
        }

        parser->startFile( path );
        qint64 line = 0;
        for ( int start = 0; start < content.size() && !interrupted_; ) {
            int end = content.indexOf( '\n', start );
            if ( end < 0 )
                end = content.size();
            QString text = QString::fromUtf8( content.constData() + start, end - start );
            if ( text.endsWith( '\r' ) )
                text.chop( 1 );
            parser->addLine( line++, text );
            start = end + 1;
        }
    }
}
