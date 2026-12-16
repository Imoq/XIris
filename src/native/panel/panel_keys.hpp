#pragma once
// Typing in the panel: while a text box has the keyboard, what is typed goes to it and the game sees no key pressed. FFXI
// reads keys twice: from its DirectInput keyboard each frame (the keys down, then the presses since) and from its window
// messages (chat). Both are kept from it here, under Ashita, under Windower and with neither; their key binds wait too.
// Add-ons see none of it either: the messages are taken ahead of them (panel.cpp, go_first).
#include <windows.h>

namespace xi12::panel {
// Follows the game's keyboard, once it has made one. False while it cannot: then there must be no text box, since what is
// typed is read off that keyboard alone (Ashita and Windower take a bound key's messages for themselves).
bool follow_game_keyboard();
void unfollow_game_keyboard();
void set_typing(bool on);
void keys_in();                        // what was typed since the last frame, to ImGui
bool keep_key(unsigned key, LPARAM l);   // a key message as a keyboard hook has it: true when neither add-ons nor the game may see it
bool put_pointer(void **slot, void *value);   // writes a pointer in a page that may be read-only
}
