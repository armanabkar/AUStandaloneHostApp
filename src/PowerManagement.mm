#import <Foundation/Foundation.h>

namespace
{
    __strong id<NSObject> audioPowerActivity = nil;
}

void beginAudioPowerActivity() noexcept
{
    @autoreleasepool
    {
        if (audioPowerActivity != nil)
            return;

        const NSActivityOptions options =
            NSActivityUserInitiated |
            NSActivityIdleSystemSleepDisabled;

        audioPowerActivity =
            [[NSProcessInfo processInfo]
                beginActivityWithOptions:options
                reason:@"Keeping real-time guitar audio active"];
    }
}

void endAudioPowerActivity() noexcept
{
    @autoreleasepool
    {
        if (audioPowerActivity == nil)
            return;

        [[NSProcessInfo processInfo]
            endActivity:audioPowerActivity];

        audioPowerActivity = nil;
    }
}