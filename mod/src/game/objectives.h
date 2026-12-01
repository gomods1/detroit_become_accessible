#pragma once
#include <string>
#include <vector>

// Objective changes as the game makes them. The HUD's objective list (MP_TASK_LIST) only receives its texts when it
// is shown (an objective popping up, or the player holding the right button), so an objective set while the list
// stays hidden used to go unheard for minutes (03K "CONSUELA A ALICE", 04K "VUELVE CON ALICE").
// FUN_14091d120(task, state, const QDString* text, bool markPending, bool silent) writes a task's text for a state
// (task + 0xf8 + state * 0x50; QDString: char* at +0x00, int length at +0x48) and, when markPending, raises the
// task's "show this text" flag (+0x2ea) that the HUD consumes when it next shows the list (FUN_140b72060). Writes
// without markPending count too (06CB's EYE objective, 2026-12-01: written to states 0-4 with no flag).
namespace dbha::objectives {

void Init();  // installs the hook (before hooks::EnableAll)
// Texts (loc keys such as "$THOUGHTS_0401K_BACKTOALICE", as the game stores them) set as new pending objectives
// since the last call.
std::vector<std::string> TakeChanged();

}  // namespace dbha::objectives
