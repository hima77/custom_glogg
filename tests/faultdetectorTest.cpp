#include <QDir>
#include <QFile>
#include <QStringList>

#include "gmock/gmock.h"

#include "faultdetector.h"

using namespace testing;

namespace {
QList<Fault> detect( const QString& text, FaultDetector* detector = nullptr )
{
    FaultDetector local;
    FaultDetector& used = detector ? *detector : local;
    const QStringList lines = text.split( '\n' );
    for ( int i = 0; i < lines.size(); ++i )
        used.addLine( i, lines[i] );
    used.finish( LineClock() );
    return used.faults();
}

const char* const NULL_POINTER =
"[  100.000000] [3: kworker/3:1:  321] usb: something normal\n"
"[  100.100000] [3: kworker/3:1:  321] Unable to handle kernel NULL pointer dereference at virtual address 0000000000000018\n"
"[  100.100001] [3: kworker/3:1:  321] Mem abort info:\n"
"[  100.100002] [3: kworker/3:1:  321] Internal error: Oops: 96000005 [#1] PREEMPT SMP\n"
"[  100.100003] [3: kworker/3:1:  321] CPU: 3 PID: 321 Comm: kworker/3:1 Tainted: G        W  O      5.15.123-android13 #1\n"
"[  100.100004] [3: kworker/3:1:  321] Hardware name: Samsung Q5Q\n"
"[  100.100005] [3: kworker/3:1:  321] pc : dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]\n"
"[  100.100006] [3: kworker/3:1:  321] lr : usb_ep_queue+0x40/0x120\n"
"[  100.100007] [3: kworker/3:1:  321] Call trace:\n"
"[  100.100008] [3: kworker/3:1:  321]  dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]\n"
"[  100.100009] [3: kworker/3:1:  321]  usb_ep_queue+0x40/0x120\n"
"[  100.100010] [3: kworker/3:1:  321]  mtp_send_work+0x88/0x200 [usb_f_mtp]\n"
"[  100.100011] [3: kworker/3:1:  321]  process_one_work+0x1a0/0x400\n"
"[  100.100012] [3: kworker/3:1:  321] Code: f9400000 (f9400c01)\n"
"[  100.200000] [3: kworker/3:1:  321] Kernel panic - not syncing: Oops: Fatal exception\n"
"[  100.200001] [3: kworker/3:1:  321] SMP: stopping secondary CPUs\n";

QString detail( const Fault& fault, const QString& name )
{
    for ( const Fault::Detail& item : fault.details )
        if ( item.name.contains( name ) )
            return item.value;
    return QString();
}
}

TEST( FaultDetectorTest, PanicIsExplained ) {
    const auto faults = detect( NULL_POINTER );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Panic ) );
    ASSERT_TRUE( fault.certain );
    // The line of the first error, not the one of the panic
    ASSERT_THAT( fault.line, Eq( 1 ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "[100.100000]" ) ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "dwc3_msm", "usb_f_mtp", "usb_ep" } ) );
    ASSERT_THAT( detail( fault, "(pc)" ), Eq( QString( "dwc3_gadget_ep_queue+0x2c/0x1a0 [dwc3_msm]" ) ) );
    ASSERT_THAT( detail( fault, "panic" ), Eq( QString( "Oops: Fatal exception" ) ) );
    ASSERT_THAT( fault.details[0].line, Eq( 14 ) );
    ASSERT_THAT( detail( fault, "CPU" ), Eq( QString( "3" ) ) );
    ASSERT_THAT( fault.stack.size(), Eq( 4 ) );
    const QString meaning = fault.meaning.join( "\n" );
    ASSERT_TRUE( meaning.contains( "NULL" ) );
    ASSERT_TRUE( meaning.contains( "0x18" ) );
    ASSERT_TRUE( meaning.contains( "dwc3_gadget_ep_queue" ) );
}

TEST( FaultDetectorTest, SamePanicInSeveralSectionsIsReportedOnce ) {
    const QString text = QString( "------ KERNEL LOG (dmesg) ------\n" ) + NULL_POINTER
        + "------ LAST KMSG (/proc/last_kmsg) ------\n" + NULL_POINTER;
    ASSERT_THAT( detect( text ).size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, OopsWithoutPanicIsOnlySuspected ) {
    const QString text = NULL_POINTER;
    const auto faults = detect( text.left( text.indexOf( "[  100.200000]" ) ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
}

TEST( FaultDetectorTest, PoisonedAddressesAreExplained ) {
    const auto meaning = []( const char* address ) {
        return detect( QString( "<1>[    5.000000] Unable to handle kernel paging request at virtual address %1\n"
                    "<0>[    5.000001] Kernel panic - not syncing: Oops: Fatal exception" ).arg( address ) )
            .value( 0 ).meaning.join( "\n" );
    };
    ASSERT_TRUE( meaning( "dead000000000100" ).contains( "LIST_POISON" ) );
    ASSERT_TRUE( meaning( "006b6b6b6b6b6b6b" ).contains( "use-after-free" ) );
}

TEST( FaultDetectorTest, KernelLockupIsAWatchdog ) {
    const auto faults = detect(
            "[  200.000000] [C2] watchdog: BUG: soft lockup - CPU#2 stuck for 23s! [kworker/2:1:77]\n"
            "[  200.000001] [C2] CPU: 2 PID: 77 Comm: kworker/2:1 Not tainted 6.1.25-android14 #1\n"
            "[  200.000002] [C2] pc : max77705_irq_thread+0x20/0x100 [max77705]\n"
            "[  200.000003] [C2] Call trace:\n"
            "[  200.000004] [C2]  max77705_irq_thread+0x20/0x100 [max77705]\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::Watchdog ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "max77705" } ) );
    ASSERT_TRUE( faults[0].meaning.join( "" ).contains( "kworker/2:1:77" ) );
}

TEST( FaultDetectorTest, HungTaskGivesTheLockAndTheCaller ) {
    const auto faults = detect(
            "[  500.000000] INFO: task usb_daemon:1234 blocked for more than 120 seconds.\n"
            "[  500.000001]       Tainted: G           O      5.15.1 #1\n"
            "[  500.000002] Call trace:\n"
            "[  500.000003]  __switch_to+0x100/0x200\n"
            "[  500.000004]  __schedule+0x500/0x900\n"
            "[  500.000005]  schedule+0x40/0xa0\n"
            "[  500.000006]  schedule_preempt_disabled+0x10/0x20\n"
            "[  500.000007]  __mutex_lock+0x300/0x700\n"
            "[  500.000008]  mutex_lock+0x20/0x30\n"
            "[  500.000009]  typec_set_mode+0x34/0x90 [typec]\n"
            "[  500.000010]  el0_svc+0x10/0x20\n"
            "[  500.000011] INFO: task usb_daemon:1234 is blocked on a mutex likely owned by task pd_worker:88.\n"
            "[  530.000000] Kernel panic - not syncing: hung_task: blocked tasks\n" );
    ASSERT_THAT( faults.size(), Eq( 2 ) );
    // (what is certain first)
    ASSERT_THAT( faults[0].kind, Eq( Fault::Panic ) );
    const Fault& fault = faults[1];
    ASSERT_THAT( fault.kind, Eq( Fault::Deadlock ) );
    ASSERT_FALSE( fault.certain );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "typec" } ) );
    ASSERT_THAT( fault.locks.size(), Eq( 1 ) );
    ASSERT_THAT( fault.locks[0].waitsFor, Eq( QString( "mutex" ) ) );
    ASSERT_THAT( fault.locks[0].waitLocation, Eq( QString( "typec_set_mode+0x34/0x90 [typec]" ) ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "pd_worker:88" ) ) );
}

TEST( FaultDetectorTest, LockdepGivesBothLocks ) {
    const auto faults = detect(
            "[   50.000000] ======================================================\n"
            "[   50.000001] WARNING: possible circular locking dependency detected\n"
            "[   50.000002] 5.15.1 #1 Tainted: G           O\n"
            "[   50.000003] ------------------------------------------------------\n"
            "[   50.000004] kworker/1:2/123 is trying to acquire lock:\n"
            "[   50.000005] ffffff8012345678 (&dwc->mutex){+.+.}-{3:3}, at: dwc3_suspend+0x20/0x80 [dwc3]\n"
            "[   50.000006] \n"
            "[   50.000007] but task is already holding lock:\n"
            "[   50.000008] ffffff8087654321 (&(&port->lock)->rlock){+.+.}-{3:3}, at: typec_work+0x44/0x100 [typec]\n"
            "[   50.000009] which lock already depends on the new lock.\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "dwc3", "typec" } ) );
    ASSERT_THAT( faults[0].locks.size(), Eq( 1 ) );
    const Fault::Lock& lock = faults[0].locks[0];
    ASSERT_THAT( lock.thread, Eq( QString( "kworker/1:2/123" ) ) );
    ASSERT_THAT( lock.waitsFor, Eq( QString( "&dwc->mutex" ) ) );
    ASSERT_THAT( lock.holds, Eq( QString( "&(&port->lock)->rlock" ) ) );
    ASSERT_THAT( lock.holdLocation, Eq( QString( "typec_work+0x44/0x100 [typec]" ) ) );
}

namespace {
QString thread( const char* name, int tid, const char* state, const QString& frames )
{
    return QString( "\"%1\" prio=5 tid=%2 %3\n  | group=\"main\" sCount=1\n  | held mutexes=\n%4\n" )
        .arg( name ).arg( tid ).arg( state, frames );
}
const char* const TRACE_START = "----- pid 1500 at 2026-10-27 01:55:16.723606552+0900 -----\nCmd line: system_server\n";
}

TEST( FaultDetectorTest, DeadlockOfTheThreadsGivesTheLocations ) {
    const QString text = TRACE_START
        + thread( "main", 1, "Blocked",
            "  at com.android.server.usb.UsbPortManager.getPorts(UsbPortManager.java:210)\n"
            "  - waiting to lock <0x0a1b2c3d> (a java.lang.Object) held by thread 25\n"
            "  at com.android.server.usb.UsbDeviceManager.update(UsbDeviceManager.java:900)\n"
            "  - locked <0x01020304> (a com.android.server.usb.UsbDeviceManager)" )
        + thread( "android.fg", 25, "Blocked",
            "  at com.android.server.usb.UsbDeviceManager.isReady(UsbDeviceManager.java:300)\n"
            "  - waiting to lock <0x01020304> (a com.android.server.usb.UsbDeviceManager) held by thread 1\n"
            "  at com.android.server.usb.UsbPortManager.handle(UsbPortManager.java:450)\n"
            "  - locked <0x0a1b2c3d> (a java.lang.Object)" )
        + thread( "binder:1", 30, "Blocked",
            "  at com.android.server.usb.UsbService.dump(UsbService.java:50)\n"
            "  - waiting to lock <0x01020304> (a com.android.server.usb.UsbDeviceManager) held by thread 1" )
        + "----- end 1500 -----\n";
    const auto faults = detect( text );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_TRUE( fault.certain );
    ASSERT_THAT( fault.kind, Eq( Fault::Deadlock ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "10-27 01:55:16.723" ) ) );
    ASSERT_THAT( fault.locks.size(), Eq( 2 ) );
    ASSERT_THAT( fault.locks[0].thread, Eq( QString( "\"main\" tid=1" ) ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "\"android.fg\" tid=25" ) ) );
    ASSERT_THAT( fault.locks[0].waitLocation,
            Eq( QString( "com.android.server.usb.UsbPortManager.getPorts(UsbPortManager.java:210)" ) ) );
    ASSERT_THAT( fault.locks[0].holdLocation,
            Eq( QString( "com.android.server.usb.UsbDeviceManager.update(UsbDeviceManager.java:900)" ) ) );
    ASSERT_THAT( fault.locks[1].holdLocation,
            Eq( QString( "com.android.server.usb.UsbPortManager.handle(UsbPortManager.java:450)" ) ) );
    ASSERT_TRUE( fault.modules.contains( "UsbDeviceManager" ) );
    ASSERT_TRUE( fault.modules.contains( "UsbPortManager" ) );

    // Same traces in another section
    ASSERT_THAT( detect( text + "------ OTHER ------\n" + text ).size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, LockHeldDuringABinderCallIsSuspected ) {
    const auto faults = detect( TRACE_START
        + thread( "main", 1, "Blocked",
            "  at com.a.Foo.get(Foo.java:1)\n"
            "  - waiting to lock <0x0a> (a com.a.Foo) held by thread 7" )
        + thread( "worker", 7, "Native",
            "  at android.os.BinderProxy.transactNative(Native method)\n"
            "  at android.os.BinderProxy.transact(BinderProxy.java:600)\n"
            "  at com.a.Foo.call(Foo.java:9)\n"
            "  - locked <0x0a> (a com.a.Foo)" ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].locks.size(), Eq( 2 ) );
    ASSERT_THAT( faults[0].locks[0].thread, Eq( QString( "\"worker\" tid=7" ) ) );
    ASSERT_THAT( faults[0].locks[0].holdLocation, Eq( QString( "com.a.Foo.call(Foo.java:9)" ) ) );
    ASSERT_TRUE( faults[0].meaning.join( "" ).contains( "binder" ) );
}

TEST( FaultDetectorTest, IdleThreadsAreNotADeadlock ) {
    ASSERT_TRUE( detect( TRACE_START + thread( "ReferenceQueueDaemon", 5, "Waiting",
            "  at java.lang.Object.wait(Native method)\n"
            "  - waiting on <0x0ba754fe> (a java.lang.Class<java.lang.ref.ReferenceQueue>)\n"
            "  at java.lang.Daemons$ReferenceQueueDaemon.runInternal(Daemons.java:262)\n"
            "  - locked <0x0ba754fe> (a java.lang.Class<java.lang.ref.ReferenceQueue>)" ) ).isEmpty() );
}

TEST( FaultDetectorTest, FrameworkWatchdogGivesTheLock ) {
    const QString start = "12-26 10:00:00.000  1000  1500  1600 W Watchdog: ";
    const auto faults = detect(
        start + "*** WATCHDOG KILLING SYSTEM PROCESS: Blocked in monitor com.android.server.am.ActivityManagerService "
            "on foreground thread (android.fg), Blocked in handler on main thread (main)\n"
        + start + "android.fg annotated stack trace:\n"
        + start + "    at com.android.server.am.ActivityManagerService.monitor(ActivityManagerService.java:15000)\n"
        + start + "    - waiting to lock <0x0a> (a com.android.server.am.ActivityManagerService)\n"
        + start + "main annotated stack trace:\n"
        + start + "    at com.android.server.usb.UsbService.run(UsbService.java:12)\n"
        + start + "    - locked <0x0a> (a com.android.server.am.ActivityManagerService)\n"
        + start + "*** GOODBYE!\n"
        "------ EVENT LOG ------\n"
        "12-26 10:00:00.001  1000  1500  1600 I watchdog: Blocked in monitor com.android.server.am.ActivityManagerService "
            "on foreground thread (android.fg), Blocked in handler on main thread (main)\n" );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    const Fault& fault = faults[0];
    ASSERT_THAT( fault.kind, Eq( Fault::Watchdog ) );
    ASSERT_THAT( fault.timeText(), Eq( QString( "12-26 10:00:00.000" ) ) );
    ASSERT_THAT( fault.details.size(), Eq( 2 ) );
    ASSERT_THAT( fault.modules, Eq( QStringList{ "ActivityManagerService", "UsbService" } ) );
    ASSERT_THAT( fault.locks.size(), Eq( 2 ) );
    ASSERT_THAT( fault.locks[0].heldBy, Eq( QString( "main" ) ) );
    ASSERT_THAT( fault.locks[1].holdLocation,
            Eq( QString( "com.android.server.usb.UsbService.run(UsbService.java:12)" ) ) );
}

TEST( FaultDetectorTest, OnlyTheLongWaitsForALockAreKept ) {
    const QString line = "12-26 10:00:0%1.000  1000  2436  3078 W system_server: Long monitor contention with owner "
        "binder:2436_20 (8326) at void com.a.Search.get(int)(Search.java:12) waiters=0 in void com.b.Monitor.run() for %2\n";
    const auto faults = detect( line.arg( 1 ).arg( "245ms" ) + line.arg( 2 ).arg( "1.5s" ) + line.arg( 3 ).arg( "2.500s" ) );
    ASSERT_THAT( faults.size(), Eq( 1 ) );
    ASSERT_FALSE( faults[0].certain );
    ASSERT_THAT( faults[0].count, Eq( 2 ) );
    ASSERT_THAT( faults[0].line, Eq( 2 ) );
    ASSERT_THAT( faults[0].modules, Eq( QStringList{ "Search", "Monitor" } ) );
    ASSERT_THAT( faults[0].locks[1].holdLocation, Eq( QString( "com.a.Search.get(Search.java:12)" ) ) );
}

TEST( FaultDetectorTest, OrdinaryLinesAreIgnored ) {
    FaultDetector detector;
    ASSERT_TRUE( detect(
            "[    1.000000] Kernel command line: errors=panic panic=5 softdog\n"
            "[    2.000000] init: mount /data errors=panic\n"
            "[    3.000000] !@Sync: 12\n"
            "[ro.boot.bootreason]: [reboot,shell]\n"
            "12-26 10:00:01.000  1000  2436  3078 I Watchdog: !@Sync: 12 [2026-12-26 10:00:01.000]\n"
            "12-26 10:00:02.000  1000  2436  3078 D BUG: : Kernel panic - not syncing in a text\n"
            "2026-09-04 02:59:56+0900 |    ON    | NP    | F946NKSS6GZH5", &detector ).isEmpty() );
    ASSERT_THAT( detector.bootReasons().size(), Eq( 1 ) );
}

TEST( FaultDetectorTest, ReasonsOfTheRestartsAreUsed ) {
    const auto faults = detect(
            "[ro.boot.bootreason]: [kernel_panic,null]\n"
            "2026-09-04 02:59:56+0900 |    ON    | DP    | F946NKSS6GZH5\n" );
    ASSERT_THAT( faults.size(), Eq( 2 ) );
    ASSERT_THAT( faults[0].kind, Eq( Fault::Panic ) );
    ASSERT_THAT( faults[1].kind, Eq( Fault::Watchdog ) );
}

TEST( FaultReportTest, ContentIsEscapedAndSaved ) {
    FaultReport report;
    report.faults = detect( TRACE_START + thread( "<b>main", 1, "Blocked",
                "  at com.a.Foo.get(Foo.java:1)\n"
                "  - waiting to lock <0x0a> (a com.a.Foo) held by thread 2" )
            + thread( "other", 2, "Native", "  at com.a.Foo.call(Foo.java:9)\n  - locked <0x0a> (a com.a.Foo)" ) );
    ASSERT_THAT( report.faults.size(), Eq( 1 ) );
    const QString html = FaultReport::toHtml( report.faults[0], 1, true );
    ASSERT_FALSE( html.contains( "<b>main" ) );
    ASSERT_TRUE( html.contains( "&lt;b&gt;main" ) );
    ASSERT_TRUE( html.contains( "href=\"line:" ) );
    ASSERT_TRUE( report.toMarkdown().contains( "Foo.java:9" ) );

    QString error;
    const QString directory = report.save( &error );
    ASSERT_FALSE( directory.isEmpty() );
    ASSERT_TRUE( QFile::exists( directory + "/faults.html" ) );
    ASSERT_TRUE( QFile::exists( directory + "/faults.md" ) );
    QDir( directory ).removeRecursively();
}
