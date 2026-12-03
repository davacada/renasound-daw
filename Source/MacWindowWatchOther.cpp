#include "MacWindowWatch.h"
#if ! JUCE_MAC
namespace rs
{
void watchWindowForRedraws (juce::Component&, std::function<void()>) {}
void stopWatchingWindow (juce::Component&) {}
}
#endif
