// Part of Iron Signal. Checks which pointer events come out of finger gestures.
#include "touch.h"
#include <stdio.h>
#include <string>

static std::string Log;
static bool IsPlacing = false, IsFraming = false, CanDouble = false;
static float PanX, PanY, Factor;

static void Button(int button, bool release, float, float)
{
    Log += button == 0 ? (release ? "l" : "L") : (release ? "r" : "R");
}
static void Hover(float, float)
{
}
static void Pan(float dx, float dy)
{
    PanX += dx;
    PanY += dy;
}
static void Zoom(float factor, float, float)
{
    Factor *= factor;
}
static bool On_Map(float x, float)
{
    return x < 800;
}
static bool Placing()
{
    return IsPlacing;
}

static bool Framing(bool finished)
{
    bool on = IsFraming;
    IsFraming = IsFraming && !finished;
    return on;
}
static bool Double(float, float)
{
    Log += CanDouble ? "2" : "";
    return CanDouble;
}

// The game asks every 20 milliseconds.
static void Rest(TouchGestures& touch, unsigned until)
{
    for (unsigned time = until - 400; time <= until; time += 20) {
        touch.Update(time);
    }
}

static int Failures = 0;
static void Expect(const char* name, bool good)
{
    if (!good) {
        printf("FAILED: %s (events \"%s\", pan %g %g, zoom %g)\n", name, Log.c_str(), PanX, PanY, Factor);
        Failures++;
    }
    Log.clear();
    PanX = PanY = 0;
    Factor = 1;
}

int main()
{
    const TouchTarget target = {Button, Hover, Pan, Zoom, On_Map, Placing, Framing, Double};
    TouchGestures touch(target);
    touch.Set_Unit(5);
    Factor = 1;

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 0);
    touch.Finger(TOUCH_MOVE, 1, 104, 101, 40);
    touch.Finger(TOUCH_UP, 1, 104, 101, 80);
    Expect("tap", Log == "Ll" && PanX == 0);

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 200);
    touch.Update(900);
    touch.Finger(TOUCH_UP, 1, 100, 100, 901);
    Expect("tap during a slow picture", Log == "Ll");

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 1000);
    touch.Finger(TOUCH_MOVE, 1, 130, 100, 1040);
    touch.Finger(TOUCH_MOVE, 1, 160, 110, 1080);
    Rest(touch, 2000);
    touch.Finger(TOUCH_UP, 1, 160, 110, 2010);
    Expect("drag", Log == "" && PanX == 60 && PanY == 10);

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 3000);
    Rest(touch, 3400);
    touch.Finger(TOUCH_MOVE, 1, 200, 200, 3500);
    touch.Finger(TOUCH_UP, 1, 220, 220, 3600);
    Expect("selection frame", Log == "Ll" && PanX == 0);

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 4000);
    Rest(touch, 4400);
    touch.Finger(TOUCH_UP, 1, 100, 100, 4500);
    Expect("long tap", Log == "Ll");

    IsFraming = true;
    touch.Finger(TOUCH_DOWN, 1, 100, 100, 4600);
    touch.Finger(TOUCH_MOVE, 1, 200, 200, 4640);
    touch.Finger(TOUCH_UP, 1, 200, 200, 4680);
    Expect("frame mode", Log == "Ll" && PanX == 0 && !IsFraming);

    for (unsigned pass = 0; pass < 2; pass++) {
        CanDouble = pass == 1;
        for (unsigned time = 4700 + pass * 1000u; time < 5000 + pass * 1000u; time += 200) {
            touch.Finger(TOUCH_DOWN, 1, 100, 100, time);
            touch.Finger(TOUCH_UP, 1, 100, 100, time + 60);
        }
        Expect("two taps", Log == (CanDouble ? "Ll2" : "LlLl"));
    }

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 5000);
    touch.Finger(TOUCH_DOWN, 2, 200, 100, 5010);
    touch.Finger(TOUCH_MOVE, 2, 300, 100, 5050);
    touch.Finger(TOUCH_UP, 1, 100, 100, 5100);
    touch.Finger(TOUCH_MOVE, 2, 500, 100, 5150);
    touch.Finger(TOUCH_UP, 2, 500, 100, 5200);
    Expect("pinch", Log == "" && Factor > 1.99f && Factor < 2.01f && PanX == 50);

    touch.Finger(TOUCH_DOWN, 1, 100, 100, 6000);
    touch.Finger(TOUCH_DOWN, 2, 200, 100, 6010);
    touch.Finger(TOUCH_UP, 2, 200, 100, 6100);
    touch.Finger(TOUCH_UP, 1, 100, 100, 6110);
    Expect("two finger tap", Log == "Rr");

    touch.Finger(TOUCH_DOWN, 1, 900, 100, 7000);
    Expect("button down", Log == "L");
    touch.Finger(TOUCH_UP, 1, 900, 100, 7100);
    Expect("button up", Log == "l");

    IsPlacing = true;
    touch.Finger(TOUCH_DOWN, 1, 100, 100, 8000);
    touch.Finger(TOUCH_MOVE, 1, 300, 300, 8100);
    Expect("carry", Log == "" && PanX == 0);
    touch.Finger(TOUCH_UP, 1, 300, 300, 8200);
    Expect("place", Log == "Ll");
    IsPlacing = false;

    touch.Finger(TOUCH_DOWN, 1, 900, 100, 9000);
    touch.Cancel();
    Expect("cancel", Log == "Ll");
    touch.Finger(TOUCH_UP, 1, 900, 100, 9100);
    Expect("late finger", Log == "");

    printf(Failures == 0 ? "touch: all good\n" : "touch: %d failed\n", Failures);
    return Failures;
}
