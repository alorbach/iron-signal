// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
#include "touch.h"
#include <math.h>

static const unsigned HOLD_TIME = 330;  // Milliseconds until a resting finger counts as holding.
static const unsigned SHORT_TIME = 260; // Longest tap with two fingers.
static const unsigned LONGEST_GAP = 70; // Slow pictures must not turn a tap into holding.
static const unsigned DOUBLE_TIME = 380; // Longest time from one tap to the next.
static const float SLACK = 2.2f;        // Movement in units that still counts as resting.

TouchGestures::TouchGestures(TouchTarget const& target)
    : Target(target)
    , Unit(6.0f)
    , State(IDLE)
    , Count(0)
    , StartX(0)
    , StartY(0)
    , StartTime(0)
    , LastTime(0)
    , RestTime(0)
    , PinchLength(0)
    , PinchX(0)
    , PinchY(0)
    , PinchMoved(false)
    , HasTapped(false)
    , TapX(0)
    , TapY(0)
    , TapTime(0)
{
    Fingers[0].Id = Fingers[1].Id = 0;
    Fingers[0].X = Fingers[0].Y = Fingers[1].X = Fingers[1].Y = 0;
}

void TouchGestures::Start_Pinch(unsigned now)
{
    float dx = Fingers[0].X - Fingers[1].X, dy = Fingers[0].Y - Fingers[1].Y;
    PinchLength = sqrtf(dx * dx + dy * dy);
    PinchX = (Fingers[0].X + Fingers[1].X) / 2;
    PinchY = (Fingers[0].Y + Fingers[1].Y) / 2;
    PinchMoved = false;
    StartTime = now;
    State = PINCHING;
}

void TouchGestures::Tap(float x, float y, unsigned now)
{
    if (HasTapped && now - TapTime < DOUBLE_TIME && hypotf(x - TapX, y - TapY) < 2 * SLACK * Unit && Target.Double(x, y)) {
        HasTapped = false;
        return;
    }
    HasTapped = true;
    TapX = x;
    TapY = y;
    TapTime = now;
    Target.Hover(x, y);
    Target.Button(0, false, x, y);
    Target.Button(0, true, x, y);
}

void TouchGestures::Finger(TouchPhase phase, long long id, float x, float y, unsigned now)
{
    int index = -1;
    for (int i = 0; i < Count; i++) {
        if (Fingers[i].Id == id) {
            index = i;
        }
    }

    if (phase == TOUCH_DOWN) {
        if (index >= 0 || Count >= 2) {
            return;
        }
        Point point = {id, x, y};
        Fingers[Count++] = point;
        if (Count == 1) {
            StartX = x;
            StartY = y;
            StartTime = LastTime = now;
            RestTime = 0;
            Target.Hover(x, y);
            if (!Target.On_Map(x, y)) {
                State = BUTTONS;
                Target.Button(0, false, x, y);
            } else {
                State = Target.Placing() ? CARRYING : WAITING;
            }
        } else if (State == WAITING || State == PANNING || State == HOLDING || State == CARRYING) {
            Start_Pinch(now);
        }
        return;
    }
    if (index < 0) {
        return;
    }
    float dx = x - Fingers[index].X, dy = y - Fingers[index].Y;
    Fingers[index].X = x;
    Fingers[index].Y = y;

    if (phase == TOUCH_MOVE) {
        float away = hypotf(x - StartX, y - StartY);
        switch (State) {
        case BUTTONS:
        case FRAMING:
        case CARRYING:
            if (index == 0) {
                Target.Hover(x, y);
            }
            break;
        case WAITING:
            if (away > SLACK * Unit) {
                if (Target.Framing(false)) {
                    State = FRAMING;
                    Target.Button(0, false, StartX, StartY);
                    Target.Hover(x, y);
                } else {
                    State = PANNING;
                    Target.Pan(x - StartX, y - StartY);
                }
            }
            break;
        case PANNING:
            Target.Pan(dx, dy);
            break;
        case HOLDING:
            if (away > SLACK * Unit) {
                State = FRAMING;
                Target.Button(0, false, StartX, StartY);
                Target.Hover(x, y);
            }
            break;
        case PINCHING: {
            float lx = Fingers[0].X - Fingers[1].X, ly = Fingers[0].Y - Fingers[1].Y;
            float length = sqrtf(lx * lx + ly * ly);
            float mx = (Fingers[0].X + Fingers[1].X) / 2, my = (Fingers[0].Y + Fingers[1].Y) / 2;
            if (!PinchMoved && fabsf(length - PinchLength) < SLACK * Unit && hypotf(mx - PinchX, my - PinchY) < SLACK * Unit) {
                break;
            }
            PinchMoved = true;
            if (PinchLength > 1.0f && length > 1.0f) {
                Target.Zoom(length / PinchLength, PinchX, PinchY);
            }
            Target.Pan(mx - PinchX, my - PinchY);
            PinchLength = length;
            PinchX = mx;
            PinchY = my;
            break;
        }
        default:
            break;
        }
        return;
    }

    // A finger was lifted.
    if (index == 0) {
        Fingers[0] = Fingers[1];
    }
    Count--;
    switch (State) {
    case BUTTONS:
    case FRAMING:
        if (index == 0) {
            Target.Hover(x, y);
            Target.Button(0, true, x, y);
            if (State == FRAMING) {
                Target.Framing(true);
            }
            State = Count > 0 ? ENDING : IDLE;
        }
        break;
    case WAITING:
    case HOLDING: // People often rest longer on a small target.
        Tap(x, y, now);
        State = IDLE;
        break;
    case CARRYING:
        Target.Hover(x, y);
        Target.Button(0, false, x, y);
        Target.Button(0, true, x, y);
        State = IDLE;
        break;
    case PINCHING:
        if (!PinchMoved && now - StartTime < SHORT_TIME) {
            Target.Button(1, false, x, y);
            Target.Button(1, true, x, y);
        }
        State = ENDING;
        break;
    default:
        break;
    }
    if (Count == 0) {
        State = IDLE;
    }
}

void TouchGestures::Update(unsigned now)
{
    if (State != WAITING) {
        return;
    }
    unsigned gap = now - LastTime;
    LastTime = now;
    RestTime += gap < LONGEST_GAP ? gap : LONGEST_GAP;
    if (RestTime >= HOLD_TIME) {
        State = HOLDING;
    }
}

void TouchGestures::Cancel()
{
    if (State == BUTTONS || State == FRAMING) {
        Target.Button(0, true, Fingers[0].X, Fingers[0].Y);
    }
    State = IDLE;
    Count = 0;
}
