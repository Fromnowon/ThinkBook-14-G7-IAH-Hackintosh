// RidgeKeyHUD.m — Native always-on-top macOS HUD for RidgeKey fingerprint prompts.
// Event-driven via kqueue (DISPATCH_SOURCE_TYPE_VNODE) on /Library/Logs/RidgeKey/ridgekeyd.log.
// Zero polling, zero sleep assertions, never steals keyboard focus.

#import <Cocoa/Cocoa.h>
#import <QuartzCore/QuartzCore.h>
#import <fcntl.h>
#import <sys/stat.h>
#import <unistd.h>

static NSString * const kRidgeKeyLogPath = @"/Library/Logs/RidgeKey/ridgekeyd.log";

typedef NS_ENUM(NSInteger, RKPromptState) {
    RKPromptStateHidden = 0,
    RKPromptStateWaiting,
    RKPromptStateRetry,
    RKPromptStateSuccess,
    RKPromptStateFailed,
};

@interface RKNonActivatingPanel : NSPanel
@end

@implementation RKNonActivatingPanel
- (BOOL)canBecomeKeyWindow { return NO; }
- (BOOL)canBecomeMainWindow { return NO; }
@end

@interface RidgeKeyHUDController : NSObject <NSApplicationDelegate>
@property (nonatomic, strong) RKNonActivatingPanel *panel;
@property (nonatomic, strong) NSVisualEffectView *blurView;
@property (nonatomic, strong) NSView *borderOverlay;
@property (nonatomic, strong) NSView *iconBadge;
@property (nonatomic, strong) NSImageView *iconView;
@property (nonatomic, strong) NSTextField *titleLabel;
@property (nonatomic, strong) NSTextField *subtitleLabel;
@property (nonatomic, strong) NSButton *closeButton;

@property (nonatomic, assign) RKPromptState state;
@property (nonatomic, assign) NSUInteger sessionGen;
@property (nonatomic, strong) dispatch_source_t logSource;
@property (nonatomic, strong) dispatch_source_t retryOpenTimer;
@property (nonatomic, assign) int logFD;
@property (nonatomic, assign) off_t logOffset;
@property (nonatomic, assign) ino_t logInode;
@property (nonatomic, strong) NSMutableData *lineBuffer;
@property (nonatomic, copy) NSString *pendingAuthorizeApp;
@end

@implementation RidgeKeyHUDController

- (instancetype)init {
    self = [super init];
    if (self) {
        _logFD = -1;
        _lineBuffer = [NSMutableData data];
    }
    return self;
}

- (void)applicationDidFinishLaunching:(NSNotification *)notification {
    [self setupPanel];
    [self startWatchingLog];
}

- (void)applicationWillTerminate:(NSNotification *)notification {
    [self stopWatchingLog];
}

#pragma mark - UI Construction

- (void)setupPanel {
    const CGFloat width = 372.0;
    const CGFloat height = 96.0;
    NSRect frame = NSMakeRect(0, 0, width, height);

    NSWindowStyleMask mask = NSWindowStyleMaskBorderless | NSWindowStyleMaskNonactivatingPanel;
    RKNonActivatingPanel *panel = [[RKNonActivatingPanel alloc] initWithContentRect:frame
                                                                          styleMask:mask
                                                                            backing:NSBackingStoreBuffered
                                                                              defer:NO];
    panel.opaque = NO;
    panel.backgroundColor = [NSColor clearColor];
    panel.hasShadow = YES;
    panel.hidesOnDeactivate = NO;
    panel.floatingPanel = YES;
    panel.becomesKeyOnlyIfNeeded = YES;
    panel.releasedWhenClosed = NO;
    // Above normal windows, Dock, menu bar, and full-screen spaces.
    panel.level = NSScreenSaverWindowLevel;
    panel.collectionBehavior = (NSWindowCollectionBehaviorCanJoinAllSpaces |
                                NSWindowCollectionBehaviorFullScreenAuxiliary |
                                NSWindowCollectionBehaviorStationary |
                                NSWindowCollectionBehaviorIgnoresCycle);
    panel.alphaValue = 0.0;

    // Frosted dark HUD glass container + explicit dark tint subview so contrast stays crisp on bright wallpapers
    NSVisualEffectView *blur = [[NSVisualEffectView alloc] initWithFrame:NSMakeRect(0, 0, width, height)];
    blur.material = NSVisualEffectMaterialHUDWindow;
    blur.blendingMode = NSVisualEffectBlendingModeBehindWindow;
    blur.state = NSVisualEffectStateActive;
    blur.appearance = [NSAppearance appearanceNamed:NSAppearanceNameVibrantDark];
    blur.wantsLayer = YES;
    blur.layer.cornerRadius = 22.0;
    blur.layer.masksToBounds = YES;

    NSView *tintView = [[NSView alloc] initWithFrame:blur.bounds];
    tintView.wantsLayer = YES;
    tintView.layer.cornerRadius = 22.0;
    tintView.layer.backgroundColor = [[NSColor colorWithSRGBRed:0.06 green:0.08 blue:0.12 alpha:0.62] CGColor];
    [blur addSubview:tintView];

    // Subtle glowing border overlay
    NSView *border = [[NSView alloc] initWithFrame:blur.bounds];
    border.wantsLayer = YES;
    border.layer.cornerRadius = 22.0;
    border.layer.borderWidth = 2.2;
    border.layer.borderColor = [[NSColor colorWithSRGBRed:0.20 green:0.92 blue:0.52 alpha:0.95] CGColor];
    [blur addSubview:border];

    // Left circular glowing badge
    const CGFloat badgeSize = 54.0;
    NSView *badge = [[NSView alloc] initWithFrame:NSMakeRect(20, (height - badgeSize) / 2.0, badgeSize, badgeSize)];
    badge.wantsLayer = YES;
    badge.layer.cornerRadius = badgeSize / 2.0;
    badge.layer.backgroundColor = [[NSColor colorWithSRGBRed:0.14 green:0.78 blue:0.42 alpha:0.22] CGColor];
    badge.layer.borderWidth = 1.5;
    badge.layer.borderColor = [[NSColor colorWithSRGBRed:0.24 green:0.90 blue:0.52 alpha:0.75] CGColor];

    NSImageView *icon = [[NSImageView alloc] initWithFrame:NSMakeRect(9, 9, badgeSize - 18, badgeSize - 18)];
    icon.imageScaling = NSImageScaleProportionallyUpOrDown;
    [badge addSubview:icon];
    [blur addSubview:badge];

    // Title label
    NSTextField *title = [NSTextField labelWithString:@"请验证指纹"];
    title.frame = NSMakeRect(88, 50, width - 122, 24);
    title.font = [NSFont systemFontOfSize:16.5 weight:NSFontWeightSemibold];
    title.textColor = [NSColor whiteColor];
    title.lineBreakMode = NSLineBreakByTruncatingTail;
    [blur addSubview:title];

    // Subtitle label
    NSTextField *sub = [NSTextField labelWithString:@"轻触右上角电源键完成认证（也可输入密码）"];
    sub.frame = NSMakeRect(88, 22, width - 110, 22);
    sub.font = [NSFont systemFontOfSize:12.5 weight:NSFontWeightRegular];
    sub.textColor = [NSColor colorWithWhite:1.0 alpha:0.78];
    sub.lineBreakMode = NSLineBreakByTruncatingTail;
    [blur addSubview:sub];

    // Unobtrusive close button (manual dismiss without stealing focus)
    NSButton *closeBtn = [[NSButton alloc] initWithFrame:NSMakeRect(width - 32, height - 32, 22, 22)];
    closeBtn.bordered = NO;
    closeBtn.bezelStyle = NSBezelStyleInline;
    closeBtn.target = self;
    closeBtn.action = @selector(dismissManually:);
    if (@available(macOS 11.0, *)) {
        NSImage *xImg = [NSImage imageWithSystemSymbolName:@"xmark" accessibilityDescription:@"关闭"];
        NSImageSymbolConfiguration *cfg = [NSImageSymbolConfiguration configurationWithPointSize:11 weight:NSFontWeightMedium];
        closeBtn.image = [xImg imageWithSymbolConfiguration:cfg];
        closeBtn.contentTintColor = [NSColor colorWithWhite:1.0 alpha:0.55];
    } else {
        closeBtn.title = @"×";
    }
    [blur addSubview:closeBtn];

    panel.contentView = blur;
    self.panel = panel;
    self.blurView = blur;
    self.borderOverlay = border;
    self.iconBadge = badge;
    self.iconView = icon;
    self.titleLabel = title;
    self.subtitleLabel = sub;
    self.closeButton = closeBtn;
}

- (NSScreen *)targetScreen {
    NSPoint mouse = [NSEvent mouseLocation];
    for (NSScreen *s in [NSScreen screens]) {
        if (NSPointInRect(mouse, s.frame)) {
            return s;
        }
    }
    return [NSScreen mainScreen] ?: [[NSScreen screens] firstObject];
}

- (void)positionPanel {
    NSScreen *screen = [self targetScreen];
    if (!screen) return;
    NSRect vf = screen.visibleFrame;
    NSRect pf = self.panel.frame;
    CGFloat x = round(vf.origin.x + (vf.size.width - pf.size.width) / 2.0);
    CGFloat y = round(NSMaxY(vf) - pf.size.height - 22.0);
    [self.panel setFrameOrigin:NSMakePoint(x, y)];
}

- (NSImage *)symbolImage:(NSString *)name color:(NSColor *)color pointSize:(CGFloat)pt {
    if (@available(macOS 11.0, *)) {
        NSImage *img = [NSImage imageWithSystemSymbolName:name accessibilityDescription:nil];
        if (img) {
            NSImageSymbolConfiguration *cfg = [NSImageSymbolConfiguration configurationWithPointSize:pt weight:NSFontWeightMedium];
            NSImage *styled = [img imageWithSymbolConfiguration:cfg];
            self.iconView.contentTintColor = color;
            return styled;
        }
    }
    return nil;
}

- (void)applyPulseAnimation:(BOOL)enable {
    [self.iconBadge.layer removeAnimationForKey:@"rkPulse"];
    [self.borderOverlay.layer removeAnimationForKey:@"rkBorderPulse"];
    if (!enable) return;

    CABasicAnimation *pulse = [CABasicAnimation animationWithKeyPath:@"opacity"];
    pulse.fromValue = @(1.0);
    pulse.toValue = @(0.45);
    pulse.duration = 0.9;
    pulse.autoreverses = YES;
    pulse.repeatCount = HUGE_VALF;
    pulse.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
    [self.iconBadge.layer addAnimation:pulse forKey:@"rkPulse"];

    CABasicAnimation *bpulse = [CABasicAnimation animationWithKeyPath:@"opacity"];
    bpulse.fromValue = @(1.0);
    bpulse.toValue = @(0.35);
    bpulse.duration = 0.9;
    bpulse.autoreverses = YES;
    bpulse.repeatCount = HUGE_VALF;
    bpulse.timingFunction = [CAMediaTimingFunction functionWithName:kCAMediaTimingFunctionEaseInEaseOut];
    [self.borderOverlay.layer addAnimation:bpulse forKey:@"rkBorderPulse"];
}

- (void)shakePanel {
    NSRect f = self.panel.frame;
    CAKeyframeAnimation *anim = [CAKeyframeAnimation animationWithKeyPath:@"frameOrigin"];
    CGMutablePathRef path = CGPathCreateMutable();
    CGPathMoveToPoint(path, NULL, f.origin.x, f.origin.y);
    CGFloat deltas[] = {-8, 8, -6, 6, -3, 3, 0};
    for (size_t i = 0; i < sizeof(deltas)/sizeof(deltas[0]); i++) {
        CGPathAddLineToPoint(path, NULL, f.origin.x + deltas[i], f.origin.y);
    }
    anim.path = path;
    anim.duration = 0.32;
    CGPathRelease(path);
    self.panel.animations = @{@"frameOrigin": anim};
    [[self.panel animator] setFrameOrigin:f.origin];
}

#pragma mark - State Transitions

- (void)showWaitingWithTitle:(NSString *)title subtitle:(NSString *)subtitle safetyTimeout:(NSTimeInterval)timeout {
    self.state = RKPromptStateWaiting;
    self.sessionGen++;
    NSUInteger gen = self.sessionGen;

    NSColor *emerald = [NSColor colorWithSRGBRed:0.25 green:0.92 blue:0.54 alpha:1.0];
    self.titleLabel.stringValue = title;
    self.subtitleLabel.stringValue = subtitle;
    self.iconView.image = [self symbolImage:@"touchid" color:emerald pointSize:30];
    self.iconBadge.layer.backgroundColor = [[NSColor colorWithSRGBRed:0.14 green:0.78 blue:0.42 alpha:0.22] CGColor];
    self.iconBadge.layer.borderColor = [[NSColor colorWithSRGBRed:0.25 green:0.92 blue:0.54 alpha:0.85] CGColor];
    self.borderOverlay.layer.borderColor = [[NSColor colorWithSRGBRed:0.25 green:0.92 blue:0.54 alpha:0.88] CGColor];

    [self positionPanel];
    [self.panel orderFrontRegardless];
    [self applyPulseAnimation:YES];

    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
        ctx.duration = 0.16;
        self.panel.animator.alphaValue = 1.0;
    }];

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(timeout * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (self.sessionGen == gen && (self.state == RKPromptStateWaiting || self.state == RKPromptStateRetry)) {
            [self hideImmediately];
        }
    });
}

- (void)showRetryWithMessage:(NSString *)msg {
    if (self.state != RKPromptStateWaiting && self.state != RKPromptStateRetry) return;
    self.state = RKPromptStateRetry;
    NSColor *amber = [NSColor colorWithSRGBRed:1.0 green:0.70 blue:0.22 alpha:1.0];
    self.subtitleLabel.stringValue = msg ?: @"未识别，请换角度再次轻触电源键";
    self.iconView.image = [self symbolImage:@"touchid" color:amber pointSize:30];
    self.iconBadge.layer.backgroundColor = [[NSColor colorWithSRGBRed:1.0 green:0.65 blue:0.15 alpha:0.22] CGColor];
    self.iconBadge.layer.borderColor = [amber CGColor];
    self.borderOverlay.layer.borderColor = [amber CGColor];
    [self shakePanel];
}

- (void)showSuccessWithTitle:(NSString *)title subtitle:(NSString *)subtitle {
    self.state = RKPromptStateSuccess;
    self.sessionGen++;
    NSUInteger gen = self.sessionGen;

    [self applyPulseAnimation:NO];
    NSColor *green = [NSColor colorWithSRGBRed:0.22 green:0.92 blue:0.48 alpha:1.0];
    self.titleLabel.stringValue = title ?: @"指纹验证通过";
    self.subtitleLabel.stringValue = subtitle ?: @"已完成身份认证";
    self.iconView.image = [self symbolImage:@"checkmark.circle.fill" color:green pointSize:30];
    self.iconBadge.layer.backgroundColor = [[NSColor colorWithSRGBRed:0.16 green:0.84 blue:0.44 alpha:0.26] CGColor];
    self.iconBadge.layer.borderColor = [green CGColor];
    self.borderOverlay.layer.borderColor = [green CGColor];

    if (self.panel.alphaValue < 0.1) {
        [self positionPanel];
        [self.panel orderFrontRegardless];
        self.panel.alphaValue = 1.0;
    }

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.75 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (self.sessionGen == gen) {
            [self fadeOutAndHide];
        }
    });
}

- (void)showEndedWithTitle:(NSString *)title subtitle:(NSString *)subtitle flash:(BOOL)flash {
    if (self.state == RKPromptStateHidden || self.state == RKPromptStateSuccess) return;
    self.state = RKPromptStateFailed;
    self.sessionGen++;
    NSUInteger gen = self.sessionGen;

    [self applyPulseAnimation:NO];
    if (!flash) {
        [self fadeOutAndHide];
        return;
    }

    NSColor *coral = [NSColor colorWithSRGBRed:1.0 green:0.42 blue:0.38 alpha:1.0];
    self.titleLabel.stringValue = title ?: @"指纹验证已结束";
    self.subtitleLabel.stringValue = subtitle ?: @"可使用密码继续";
    self.iconView.image = [self symbolImage:@"xmark.circle.fill" color:coral pointSize:28];
    self.iconBadge.layer.backgroundColor = [[NSColor colorWithSRGBRed:1.0 green:0.35 blue:0.32 alpha:0.22] CGColor];
    self.iconBadge.layer.borderColor = [coral CGColor];
    self.borderOverlay.layer.borderColor = [coral CGColor];

    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(0.85 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        if (self.sessionGen == gen) {
            [self fadeOutAndHide];
        }
    });
}

- (void)fadeOutAndHide {
    self.state = RKPromptStateHidden;
    [self applyPulseAnimation:NO];
    [NSAnimationContext runAnimationGroup:^(NSAnimationContext *ctx) {
        ctx.duration = 0.20;
        self.panel.animator.alphaValue = 0.0;
    } completionHandler:^{
        if (self.state == RKPromptStateHidden) {
            [self.panel orderOut:nil];
        }
    }];
}

- (void)hideImmediately {
    self.state = RKPromptStateHidden;
    [self applyPulseAnimation:NO];
    self.panel.alphaValue = 0.0;
    [self.panel orderOut:nil];
}

- (void)dismissManually:(id)sender {
    self.sessionGen++;
    [self fadeOutAndHide];
}

#pragma mark - Event-Driven Log Watcher (kqueue)

- (void)stopWatchingLog {
    if (self.retryOpenTimer) {
        dispatch_source_cancel(self.retryOpenTimer);
        self.retryOpenTimer = nil;
    }
    if (self.logSource) {
        dispatch_source_cancel(self.logSource);
        self.logSource = nil;
    }
    if (self.logFD >= 0) {
        close(self.logFD);
        self.logFD = -1;
    }
}

- (void)scheduleLogReopen {
    if (self.retryOpenTimer) return;
    dispatch_source_t timer = dispatch_source_create(DISPATCH_SOURCE_TYPE_TIMER, 0, 0, dispatch_get_main_queue());
    dispatch_source_set_timer(timer, dispatch_time(DISPATCH_TIME_NOW, 3 * NSEC_PER_SEC), 5 * NSEC_PER_SEC, NSEC_PER_SEC);
    __weak typeof(self) weakSelf = self;
    dispatch_source_set_event_handler(timer, ^{
        __strong typeof(weakSelf) strongSelf = weakSelf;
        if (!strongSelf) return;
        if ([strongSelf openAndWatchFromEnd:NO]) {
            dispatch_source_cancel(strongSelf.retryOpenTimer);
            strongSelf.retryOpenTimer = nil;
        }
    });
    self.retryOpenTimer = timer;
    dispatch_resume(timer);
}

- (void)startWatchingLog {
    if (![self openAndWatchFromEnd:YES]) {
        [self scheduleLogReopen];
    }
}

- (BOOL)openAndWatchFromEnd:(BOOL)seekToEnd {
    int fd = open(kRidgeKeyLogPath.fileSystemRepresentation, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return NO;

    struct stat st;
    if (fstat(fd, &st) != 0) {
        close(fd);
        return NO;
    }

    if (self.logSource) {
        dispatch_source_cancel(self.logSource);
        self.logSource = nil;
    }
    if (self.logFD >= 0) {
        close(self.logFD);
        self.logFD = -1;
    }

    self.logFD = fd;
    self.logInode = st.st_ino;
    self.logOffset = seekToEnd ? st.st_size : 0;
    lseek(fd, self.logOffset, SEEK_SET);
    [self.lineBuffer setLength:0];

    uintptr_t mask = (DISPATCH_VNODE_WRITE | DISPATCH_VNODE_EXTEND |
                      DISPATCH_VNODE_DELETE | DISPATCH_VNODE_RENAME |
                      DISPATCH_VNODE_ATTRIB);
    dispatch_source_t src = dispatch_source_create(DISPATCH_SOURCE_TYPE_VNODE, (uintptr_t)fd, mask, dispatch_get_main_queue());
    __weak typeof(self) weakSelf = self;
    dispatch_source_set_event_handler(src, ^{
        __strong typeof(weakSelf) strongSelf = weakSelf;
        if (!strongSelf) return;
        unsigned long flags = dispatch_source_get_data(src);
        [strongSelf readNewLogBytes];
        if (flags & (DISPATCH_VNODE_DELETE | DISPATCH_VNODE_RENAME)) {
            [strongSelf reopenIfReplaced];
        }
    });
    self.logSource = src;
    dispatch_resume(src);

    if (!seekToEnd) {
        [self readNewLogBytes];
    }
    return YES;
}

- (void)reopenIfReplaced {
    struct stat pathSt;
    if (stat(kRidgeKeyLogPath.fileSystemRepresentation, &pathSt) == 0 && pathSt.st_ino != self.logInode) {
        [self openAndWatchFromEnd:NO];
    } else if (stat(kRidgeKeyLogPath.fileSystemRepresentation, &pathSt) != 0) {
        [self stopWatchingLog];
        [self scheduleLogReopen];
    }
}

- (void)readNewLogBytes {
    if (self.logFD < 0) return;

    struct stat st;
    if (fstat(self.logFD, &st) == 0 && st.st_size < self.logOffset) {
        // Log file truncated in place
        self.logOffset = 0;
        lseek(self.logFD, 0, SEEK_SET);
        [self.lineBuffer setLength:0];
    }

    uint8_t buf[4096];
    ssize_t n = 0;
    while ((n = read(self.logFD, buf, sizeof(buf))) > 0) {
        self.logOffset += n;
        [self.lineBuffer appendBytes:buf length:(NSUInteger)n];
    }

    // Extract complete lines
    const uint8_t *bytes = self.lineBuffer.bytes;
    NSUInteger len = self.lineBuffer.length;
    NSUInteger start = 0;
    for (NSUInteger i = 0; i < len; i++) {
        if (bytes[i] == '\n') {
            NSData *lineData = [NSData dataWithBytes:(bytes + start) length:(i - start)];
            NSString *line = [[NSString alloc] initWithData:lineData encoding:NSUTF8StringEncoding];
            if (line.length > 0) {
                [self handleLogLine:line];
            }
            start = i + 1;
        }
    }
    if (start > 0) {
        [self.lineBuffer replaceBytesInRange:NSMakeRange(0, start) withBytes:NULL length:0];
    }
}

#pragma mark - RidgeKey Log State Machine

- (NSString *)extractRequestedApp:(NSString *)line {
    NSRange r = [line rangeOfString:@" requested by "];
    if (r.location == NSNotFound) return nil;
    NSString *rest = [line substringFromIndex:NSMaxRange(r)];
    NSRange paren = [rest rangeOfString:@" ("];
    if (paren.location != NSNotFound) {
        rest = [rest substringToIndex:paren.location];
    }
    rest = [rest stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceAndNewlineCharacterSet]];
    if (rest.length == 0) return nil;
    NSString *base = rest.lastPathComponent;
    if ([base hasSuffix:@".appex"]) base = [base substringToIndex:base.length - 6];
    else if ([base hasSuffix:@".app"]) base = [base substringToIndex:base.length - 4];

    // Map common macOS system extensions to concise Chinese names
    if ([base containsString:@"SecurityPrivacy"] ||
        [base containsString:@"SystemSettings"] ||
        [base containsString:@"SystemPreferences"] ||
        [base containsString:@"UsersGroups"] ||
        [base containsString:@"NetworkExtension"]) {
        return @"系统设置";
    }
    if ([base containsString:@"Installer"]) {
        return @"安装器";
    }
    return base;
}

- (void)handleLogLine:(NSString *)line {
    // 1. Success events
    if ([line containsString:@"verify: matched "] ||
        [line containsString:@"authorize: matched "] ||
        [line containsString:@"authorize: fingerprint matched admin "] ||
        [line containsString:@"unlock: fingerprint matched "] ||
        ([line containsString:@"verify for "] && [line hasSuffix:@": ok"]) ||
        ([line containsString:@"authorize for "] && [line hasSuffix:@": ok"]) ||
        ([line containsString:@"identify for "] && [line hasSuffix:@": ok"])) {
        self.pendingAuthorizeApp = nil;
        if (self.state != RKPromptStateSuccess) {
            [self showSuccessWithTitle:@"指纹验证通过" subtitle:@"已完成身份认证"];
        }
        return;
    }
    if ([line containsString:@"enroll for "] && [line hasSuffix:@": ok"]) {
        [self showSuccessWithTitle:@"指纹录入完成" subtitle:@"已成功保存新指纹"];
        return;
    }
    // Cached follow-up approvals reuse the touch from <1s ago: do not re-pop or flicker HUD.
    if ([line containsString:@"authorize: "] && [line containsString:@" approved for "] && [line containsString:@" from the touch "]) {
        self.pendingAuthorizeApp = nil;
        return;
    }

    // 2. Retry / mismatch events (keep HUD visible)
    if ([line containsString:@"not one of your enrolled fingers"] ||
        [line containsString:@"no-match"]) {
        [self showRetryWithMessage:@"未识别，请调整手指角度再轻触电源键"];
        return;
    }

    // 3. Cancellation / timeout / error events
    if ([line containsString:@"timed out waiting for the sensor"] ||
        [line containsString:@"(timeout)"]) {
        self.pendingAuthorizeApp = nil;
        [self showEndedWithTitle:@"指纹等待超时" subtitle:@"可改用密码完成认证" flash:YES];
        return;
    }
    if ([line containsString:@"client disconnected - cancelling"] ||
        [line containsString:@"prompt: '"] ||
        [line containsString:@"screen unlocked"] ||
        [line containsString:@"ridgekeyd stopped"]) {
        self.pendingAuthorizeApp = nil;
        [self showEndedWithTitle:nil subtitle:nil flash:NO];
        return;
    }
    if ([line containsString:@"authorize: no enrolled admin finger"] ||
        [line containsString:@"confirmation failed:"] ||
        ([line containsString:@" failed: "] && ([line containsString:@"verify"] || [line containsString:@"enroll"] || [line containsString:@"identify"] || [line containsString:@"authorize"])) ||
        ([line containsString:@" refused: "] && ([line containsString:@"verify"] || [line containsString:@"enroll"] || [line containsString:@"identify"] || [line containsString:@"authorize"]))) {
        self.pendingAuthorizeApp = nil;
        [self showEndedWithTitle:@"指纹验证未通过" subtitle:@"请改用密码继续" flash:YES];
        return;
    }

    // 4. Start events
    // Record requesting app name; wait for actual sensor activation ("uid 0: authorize for")
    // so cached follow-up approvals never flicker the HUD.
    if ([line containsString:@"authorize: "] && [line containsString:@" requested by "]) {
        self.pendingAuthorizeApp = [self extractRequestedApp:line];
        return;
    }
    if ([line containsString:@"] uid "] && [line containsString:@": authorize for "]) {
        NSString *app = self.pendingAuthorizeApp;
        NSString *sub = app.length > 0
            ? [NSString stringWithFormat:@"轻触右上角电源键批准「%@」的请求", app]
            : @"轻触右上角电源键批准管理员请求（也可输入密码）";
        [self showWaitingWithTitle:@"管理员授权 · 请验证指纹" subtitle:sub safetyTimeout:90.0];
        return;
    }
    if ([line containsString:@"] uid "] && [line containsString:@": verify for "]) {
        [self showWaitingWithTitle:@"请验证指纹"
                          subtitle:@"轻触右上角电源键完成认证（也可输入密码）"
                     safetyTimeout:65.0];
        return;
    }
    if ([line containsString:@"] uid "] && [line containsString:@": enroll for "]) {
        [self showWaitingWithTitle:@"正在录入指纹"
                          subtitle:@"请反复轻触并抬起右上角电源键直至完成"
                     safetyTimeout:180.0];
        return;
    }
    if ([line containsString:@"] uid "] && [line containsString:@": identify for "]) {
        [self showWaitingWithTitle:@"正在识别指纹"
                          subtitle:@"请轻触右上角电源键"
                     safetyTimeout:65.0];
        return;
    }
}

@end

int main(void) {
    @autoreleasepool {
        NSApplication *app = [NSApplication sharedApplication];
        // Accessory policy: no Dock icon, no menu bar takeover, never steals focus.
        [app setActivationPolicy:NSApplicationActivationPolicyAccessory];
        RidgeKeyHUDController *delegate = [[RidgeKeyHUDController alloc] init];
        app.delegate = delegate;
        [app run];
    }
    return 0;
}
