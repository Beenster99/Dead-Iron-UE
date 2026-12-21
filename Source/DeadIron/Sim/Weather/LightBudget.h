#pragma once
// One light budget per moment (lighting plan stage "L4+ one picture", 18 Dec 2026).
//
// beenster, 18 Dec: "think of the problem holistically and solve the WHOLE problem". The 0.20.1 skies showed
// one root fault in many places: the cloud, the haze, the sky light and the fog each set their own
// brightness and colour, so a deck drew darker than the snow under it, a white haze band glowed under a
// dark deck, a storm base drew white at dusk, cloud shadows went black and an overcast day went lilac.
//
// Here the light at a moment is worked out once, from the cloud that is DRAWN (its cover, kinds and
// depth from TorqueSky::Sky) and the sun and moon: what comes through the cloud, how the ground's own
// brightness bounces back off the base, what the shade gets, what colour it all is. ADISky publishes it
// each frame (GetLightBudget); the lighting side sets the sun and sky lights, the sky light's tint, white
// balance and exposure from it, and the cloud and haze are held to its base and haze luminance. Every
// figure is physical (lux, cd/m2, linear Rec.709 colour of unit luminance), so it can be checked against
// the path tracer and photographs moment by moment.
//
// The rules it keeps whatever the weather (lightbudget_test holds them):
//  - an overcast base is never darker than the ground it lights (snow included): it is lit from above
//    and by the ground, and the ground only gets what the base passes on;
//  - shade is never black by day: the diffuse sky always reaches it;
//  - cloud is white: light through it keeps the colour of the light above it (no tint of its own);
//  - nothing jumps: every figure eases with cover, depth and the sun;
//  - by night the ground never gets less than the night floor (starlight, airglow, towns' glow on cloud).
#include "Torque/SkyModel.h"

namespace DILight
{
struct FRgb
{
	double R = 1.0, G = 1.0, B = 1.0;
	double Luma() const { return 0.2126 * R + 0.7152 * G + 0.0722 * B; }
};

struct FBudgetInputs
{
	TorqueSky::Sky Sky;            // the sky as drawn this frame (ADISky's Last)
	double MoonLux = 0.0;          // the moon's light on the ground under a clear sky (0 down or new)
	double SnowCover = 0.0;        // lying snow round about, 0 .. 1 (the ground's albedo)
	double GroundAlbedo = 0.15;    // the bare ground's (grass, heather, peat)
	double NightFloorLux = 0.01;   // the least light on the ground at night (lighting thread rule, 18 Dec)
	// [19 Dec] The drawn cloud on the sun's ray (DIWeatherMap::CoverTowardSun, the painted map M_DICloud draws),
	// 0 .. 1 each; < 0: not known (no map, or the ray leaves it), then the cover overhead stands in.
	double SunRayLow = -1.0, SunRayMid = -1.0;
};

struct FLightBudget
{
	// The cloud.
	double Tau = 0.0;              // the drawn cloud's optical depth overhead (low + middle + high), cloud-covered part
	double Cover = 0.0;            // its cover (the drawn one)
	double Closed = 0.0;           // 0 broken .. 1 a closed deck (the sun goes out)
	// The beam here, from the cloud drawn between here and the sun (the shadow you see on screen): the share of
	// the clear beam that reaches this spot (high veil and a closing cloud; broken cloud is the shadow map's), and
	// how closed the cloud on the ray is.
	// Hang the directional's strength, softness and the cloud shadows' strength off these, not off Closed.
	double SunThrough = 1.0;
	double BeamClosed = 0.0;
	double Transmit = 1.0;         // the share of the light above a cloud that comes through it, diffuse
	// The ground's light (horizontal), lux.
	double SunLux = 0.0;           // the sun's (or moon's) direct beam where no drawn cloud shades it
	FRgb SunColour;                // its colour through clear air (a low sun's red)
	FRgb BeamColour;               // the directional light's colour to use: SunColour, turning to the light that
	                               // comes through the cloud (the sun and sky above it mixed, no tint of its
	                               // own) as the deck closes: under a closed deck the light is the cloud's
	double SkyLux = 0.0;           // diffuse: the clear part of the sky, the clouds' undersides and sides
	FRgb SkyColour;
	double ClearSkyLux = 0.0;      // the diffuse a clear sky would give now (what the engine's clear-sky
	FRgb ClearSkyColour;           // atmosphere ambient stands for), and its colour
	double GlobalLux = 0.0;        // the mean on open ground (sun share + sky), what a light meter reads
	double ShadeRatio = 1.0;       // a cloud's shadow on sunlit ground: shade / sunlit, never 0 by day
	// What you see.
	double BaseLum = 0.0;          // the cloud base overhead, cd/m2 (0 with no cloud)
	FRgb BaseColour;
	double GroundLum = 0.0;        // open ground (its albedo, the snow's), cd/m2
	double HazeLum = 0.0;          // the haze's glow low down under the sky, cd/m2
	FRgb HazeColour;
	double GroundAlbedo = 0.15;
	bool bNight = false;           // the moon's or the floor's light, not the sun's
	// The light's colour as a temperature (for white balance), kelvin.
	double WhiteK = 6500.0;
	double WhiteDuv = 0.0;         // and its tint: off the Planckian line, + green, - magenta (lilac is negative)
};

FLightBudget Budget(const FBudgetInputs& In);
// What the clear-sky atmosphere's ambient light must be scaled by, channel by channel, to be the budget's
// diffuse light (the height fog's sky ambient and anything else lit by the clear-sky LUT, which knows no
// cloud), clamped to 0 .. Most.
FRgb AmbientScale(const FLightBudget& B, double Most = 2.0);
// The light under a shower's own cloud (a rain shaft's curtain is lit by it), horizontal, linear Rec.709
// lux per channel: the sun and sky above the cloud mixed white through an optical depth Tau (towering
// cumulus 80, a thundery one deeper). Not the camera's sky: the shaft stands under its own cloud.
FRgb UnderShowerLux(const FLightBudget& B, double Tau);
// The temperature (K) of a linear Rec.709 colour (McCamy's formula through CIE xy), 1500 .. 25000.
double Kelvin(const FRgb& C);
// The tint (Duv, CIE 1960 uv) of a linear Rec.709 colour: its distance off the Planckian locus at its own
// temperature, + above (green), - below (magenta); daylight sits within +-0.005.
double Duv(const FRgb& C);
}
