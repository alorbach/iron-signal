// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#ifndef RELAYDLG_H
#define RELAYDLG_H

class WinsockInterfaceClass;

// Asks for the address of the relay and the invite code. Returns false if the player changed his mind.
bool Relay_Dialog(void);

// Creates the packet transport for the network game that was chosen. With a relay this waits until the player is in
// the room and shows the invite code of a new room. Returns NULL if there is no connection.
WinsockInterfaceClass* Net_Open_Transport(void);

#endif
