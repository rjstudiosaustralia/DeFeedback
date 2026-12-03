// Optional per-user login agent. Observe the installed app even if Finder or
// Login Items launched it. A normal Quit leaves it closed until the next launch.
#import <AppKit/AppKit.h>
#include <sys/event.h>
#include <sys/wait.h>
#include <unistd.h>
#include <errno.h>

@interface Recovery : NSObject
@property (nonatomic, strong) NSURL *target;
@property (nonatomic) pid_t watchedPID;
@property (nonatomic) BOOL loggingOut;
@property (nonatomic) NSUInteger launchCount;
@end

@implementation Recovery
- (void)watch:(NSRunningApplication *)app
{
    pid_t pid = app.processIdentifier;
    if (![app.bundleURL.standardizedURL isEqual:self.target] || pid <= 0 || self.watchedPID == pid)
        return;

    int queue = kqueue();
    if (queue < 0) return;
    struct kevent change;
    EV_SET(&change, pid, EVFILT_PROC, EV_ADD | EV_ONESHOT, NOTE_EXIT | NOTE_EXITSTATUS, 0, NULL);
    if (kevent(queue, &change, 1, NULL, 0, NULL) < 0) {
        perror("Registering app exit observation");
        close(queue);
        return;
    }
    self.watchedPID = pid;
    NSUInteger launch = ++self.launchCount;
    NSLog(@"Watching app PID %d", pid);
    dispatch_async(dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
        struct kevent event;
        int count;
        do { count = kevent(queue, NULL, 0, &event, 1, NULL); } while (count < 0 && errno == EINTR);
        close(queue);
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self.watchedPID != pid) return;
            self.watchedPID = 0;
            if (count != 1 || !(event.fflags & NOTE_EXITSTATUS)) return;
            int status = (int)event.data;
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0) return;
            if (WIFSIGNALED(status) && (WTERMSIG(status) == SIGTERM || WTERMSIG(status) == SIGHUP)) return;
            NSLog(@"Abnormal app exit, scheduling reopen");
            dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC), dispatch_get_main_queue(), ^{
                if (self.loggingOut || self.launchCount != launch || self.watchedPID != 0) return;
                for (NSRunningApplication *other in NSWorkspace.sharedWorkspace.runningApplications)
                    if ([other.bundleURL.standardizedURL isEqual:self.target]) return;
                NSWorkspaceOpenConfiguration *config = [NSWorkspaceOpenConfiguration configuration];
                config.activates = NO;
                [NSWorkspace.sharedWorkspace openApplicationAtURL:self.target configuration:config
                    completionHandler:^(NSRunningApplication *opened, NSError *error) {
                        if (error) NSLog(@"Could not reopen app: %@", error.localizedDescription);
                        if (opened) dispatch_async(dispatch_get_main_queue(), ^{ [self watch:opened]; });
                    }];
            });
        });
    });
}
@end

int main(int argc, const char **argv)
{
    @autoreleasepool {
        if (argc != 2) return 2;
        Recovery *recovery = [Recovery new];
        recovery.target = [NSURL fileURLWithPath:@(argv[1]) isDirectory:YES].standardizedURL;
        NSNotificationCenter *center = NSWorkspace.sharedWorkspace.notificationCenter;
        for (NSString *name in @[NSWorkspaceWillLaunchApplicationNotification, NSWorkspaceDidLaunchApplicationNotification])
            [center addObserverForName:name object:nil queue:NSOperationQueue.mainQueue usingBlock:^(NSNotification *note) {
                [recovery watch:note.userInfo[NSWorkspaceApplicationKey]];
            }];
        [center addObserverForName:NSWorkspaceWillPowerOffNotification object:nil queue:NSOperationQueue.mainQueue
                        usingBlock:^(NSNotification *note) { recovery.loggingOut = YES; }];
        for (NSRunningApplication *app in NSWorkspace.sharedWorkspace.runningApplications)
            [recovery watch:app];
        [[NSRunLoop currentRunLoop] run];
    }
    return 0;
}
