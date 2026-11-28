#pragma once
#include <string>

// The one speech wrapper (template 8.1). Prism (x64) is loaded from the mod folder by full path and owned by a
// dedicated thread (a Prism backend is not thread-safe). Callable from any thread; never blocks the caller.
namespace dbha::speech {

void Init();
// Focus echoes and on-demand readouts. Not recorded in the event log/buffer.
void Say(const std::string& utf8, bool interrupt = false);
// Unsolicited announcements (game events, screens, popups): spoken and recorded.
void SayEvent(const std::string& utf8);
void Stop();
// Called with every SayEvent line (game text the mod announced), e.g. for scene-description anchors.
void SetObserver(void (*fn)(const std::string&));
void Shutdown();
std::string BackendName();

}  // namespace dbha::speech
