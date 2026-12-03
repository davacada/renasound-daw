#import <AppKit/AppKit.h>   // first, before any JUCE header
#include "MacWindowWatch.h"
#include <map>

namespace rs
{
namespace
{
    struct Watch { std::vector<id> observers; std::vector<id> workspaceObservers; };
    std::map<juce::Component*, Watch>& watches() { static std::map<juce::Component*, Watch> w; return w; }
}

void watchWindowForRedraws (juce::Component& window, std::function<void()> redraw)
{
    stopWatchingWindow (window);
    auto* peer = window.getPeer();
    if (peer == nullptr) return;
    auto* view = (NSView*) peer->getNativeHandle();
    NSWindow* nsWindow = [view window];
    if (nsWindow == nil) return;

    juce::Component::SafePointer<juce::Component> safe (&window);
    auto fire = std::make_shared<std::function<void()>> ([safe, redraw]
    {
        // now, and once more a moment later: macOS sometimes hands the picture back only after it has
        // finished the switch
        juce::MessageManager::callAsync ([safe, redraw] { if (safe != nullptr) redraw(); });
        juce::Timer::callAfterDelay (400, [safe, redraw] { if (safe != nullptr) redraw(); });
    });

    Watch w;
    auto* nc = [NSNotificationCenter defaultCenter];
    for (NSNotificationName name : { NSWindowDidChangeOcclusionStateNotification, NSWindowDidChangeScreenNotification,
                                     NSWindowDidChangeBackingPropertiesNotification, NSWindowDidDeminiaturizeNotification,
                                     NSWindowDidExposeNotification, NSWindowDidBecomeKeyNotification, NSWindowDidBecomeMainNotification })
        w.observers.push_back ([nc addObserverForName: name object: nsWindow queue: [NSOperationQueue mainQueue]
                                           usingBlock: ^(NSNotification*) { (*fire)(); }]);
    for (NSNotificationName name : { NSApplicationDidBecomeActiveNotification, NSApplicationDidChangeScreenParametersNotification,
                                     NSApplicationDidUnhideNotification })
        w.observers.push_back ([nc addObserverForName: name object: nil queue: [NSOperationQueue mainQueue]
                                           usingBlock: ^(NSNotification*) { (*fire)(); }]);

    auto* wnc = [[NSWorkspace sharedWorkspace] notificationCenter];
    // when the app goes to the background, close any open pop-up menu so none is left behind on screen
    w.observers.push_back ([nc addObserverForName: NSApplicationWillResignActiveNotification object: nil queue: [NSOperationQueue mainQueue]
                                       usingBlock: ^(NSNotification*) { juce::PopupMenu::dismissAllActiveMenus(); (*fire)(); }]);
    for (NSNotificationName name : { NSWorkspaceDidWakeNotification, NSWorkspaceScreensDidWakeNotification,
                                     NSWorkspaceActiveSpaceDidChangeNotification, NSWorkspaceSessionDidBecomeActiveNotification })
        w.workspaceObservers.push_back ([wnc addObserverForName: name object: nil queue: [NSOperationQueue mainQueue]
                                                     usingBlock: ^(NSNotification*) { (*fire)(); }]);
    watches()[&window] = std::move (w);
}

void stopWatchingWindow (juce::Component& window)
{
    auto it = watches().find (&window);
    if (it == watches().end()) return;
    for (id o : it->second.observers) [[NSNotificationCenter defaultCenter] removeObserver: o];
    for (id o : it->second.workspaceObservers) [[[NSWorkspace sharedWorkspace] notificationCenter] removeObserver: o];
    watches().erase (it);
}
}
