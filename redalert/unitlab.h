// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#ifndef UNITLAB_H
#define UNITLAB_H

// Measures single types of units, see ironsignal/tests/duels.py. Does nothing unless the environment asks for it.

class ObjectClass;
class TechnoClass;

// Called once in every frame of an unattended game. Runs the duels listed in the file that IRONSIGNAL_DUELS names.
void Unit_Lab_Frame(void);

// Is a list of duels running? Then no player is defeated for having nothing left.
bool Unit_Lab_Is_Busy(void);

// IRONSIGNAL_UNITSTATS: adds up what every type destroys and what is lost of it.
void Unit_Lab_Damage(TechnoClass* source, ObjectClass* victim, int damage);
void Unit_Lab_Print(void);

#endif
