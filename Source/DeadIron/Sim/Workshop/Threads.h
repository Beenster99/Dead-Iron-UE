// Which way her fixings turn (the person, 1 Dec 2026: "bolts should go anticlockwise for unscrew and
// clockwise for screw up"). Every fixing on her has a right-hand thread: bolts, screws, wheel nuts, filler
// caps, plugs. Looking at its head (from outside, along its way out of its hole), it is undone
// anticlockwise and done up clockwise. Plain C++17; drawn by Workshop/UDIWorkshopHands (the bolt being
// turned and its progress ring) and Fix/UDIFillerLook and ADIFillerCap (the caps); SimTest/Workshop checks
// the senses, Tools/bolt_test.ps1 the bolt as drawn.
#pragma once

#include <cmath>
#include <cstdint>

namespace DeadIronWorkshop
{
enum class EThreadWay : uint8_t { Undo, DoUp };

// Seen looking at its head: +1 clockwise, -1 anticlockwise.
inline int ClockSense(EThreadWay W) { return W == EThreadWay::DoUp ? 1 : -1; }

// The signed angle (radians) to turn a fixing by Amount, about its way out of its hole (the axis from its
// thread out through its head), in Unreal's frame. Unreal is left-handed: a positive turn about an axis
// pointing at you is clockwise. So doing up is positive, undoing negative.
inline double TurnAngleUE(EThreadWay W, double Amount) { return ClockSense(W) * std::fabs(Amount); }

// The same in a right-handed frame (glTF, Dead Iron's), where a positive turn about an axis pointing at you
// is anticlockwise.
inline double TurnAngleRH(EThreadWay W, double Amount) { return -ClockSense(W) * std::fabs(Amount); }

// A progress ring drawn on the screen round a fixing (screen y down, starting at the top): the way its
// share sweeps, +1 clockwise, matching the turn.
inline int RingSense(EThreadWay W) { return ClockSense(W); }
} // namespace DeadIronWorkshop
