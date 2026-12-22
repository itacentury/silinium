#ifndef SCRFCT_H
#define SCRFCT_H

void scrfct_setmemory(void);
/**
 * callkeyboard(title, clientNum): opens the keyboard on the host console and returns 1,
 * or 0 if another keyboard request is still running. The text is sent to the player as
 * notify: self waittill("keyboard_input", text);
 */
void scrfct_callkeyboard(void);

#endif /* SCRFCT_H */