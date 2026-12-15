/*
    Duotone crash reports: no App Nap (see AppNap.h). GPL-3.0, like melonDS.
*/
#include "AppNap.h"

#import <Foundation/Foundation.h>

namespace AppNap
{
void Prevent()
{
    static id activity = nil;   // (kept for the process's life: the activity lasts while it is held)
    if (activity) return;
    activity = [[NSProcessInfo processInfo] beginActivityWithOptions:NSActivityUserInitiatedAllowingIdleSystemSleep
                                                              reason:@"Duotone: the crash guard's freeze check"];
#if !__has_feature(objc_arc)
    [activity retain];
#endif
}
}
