// Part of Iron Signal. Licensed under the same terms as Vanilla Conquer (GPLv3 with additional terms).
//
// Turns finger gestures into the pointer events that the game understands.
//
//   tap on the map            left click, however long it takes
//   two taps at one place     all of a kind, see Double
//   drag                      move the view
//   hold, then drag           selection frame
//   drag in the frame mode    selection frame at once, see Framing
//   two fingers               zoom and move, a short tap with two fingers cancels
//   drag while something      moves the building or target mark, letting go places it
//   is to be placed
#ifndef COMMON_TOUCH_H
#define COMMON_TOUCH_H

enum TouchPhase
{
    TOUCH_DOWN,
    TOUCH_MOVE,
    TOUCH_UP,
};

// What the gestures need from the outside. Kept separate so that the gestures can be tested alone.
struct TouchTarget
{
    // button: 0 left, 1 right; coordinates are window pixels.
    void (*Button)(int button, bool release, float x, float y);
    void (*Hover)(float x, float y);
    void (*Pan)(float dx, float dy);
    void (*Zoom)(float factor, float x, float y); // What lies at this point stays there.
    // True if the point lies on the battlefield and not on buttons.
    bool (*On_Map)(float x, float y);
    // True while a building or a target is being placed.
    bool (*Placing)();
    // True if the next drag draws a selection frame without holding first. finished: that frame is done.
    bool (*Framing)(bool finished);
    // A second quick tap at the same place. Returns true if nothing else shall happen.
    bool (*Double)(float x, float y);
};

class TouchGestures
{
public:
    explicit TouchGestures(TouchTarget const& target);

    // unit: window pixels per millimetre or so; used as measure for "did not move".
    void Set_Unit(float unit)
    {
        Unit = unit;
    }
    void Finger(TouchPhase phase, long long id, float x, float y, unsigned now);
    // Call regularly, detects holding still.
    void Update(unsigned now);
    void Cancel();
    // True while a finger rests that would draw a selection frame now.
    bool Is_Holding(float& x, float& y) const
    {
        x = StartX;
        y = StartY;
        return State == HOLDING;
    }

private:
    enum StateType
    {
        IDLE,
        BUTTONS, // finger on a button, behaves like a mouse
        WAITING, // may become anything
        PANNING,
        HOLDING, // held long enough, not moved yet
        FRAMING, // draws the selection frame
        CARRYING,
        PINCHING,
        ENDING, // waits until all fingers are gone
    };
    struct Point
    {
        long long Id;
        float X, Y;
    };

    void Start_Pinch(unsigned now);
    void Tap(float x, float y, unsigned now);

    TouchTarget Target;
    float Unit;
    StateType State;
    Point Fingers[2];
    int Count;
    float StartX, StartY;
    unsigned StartTime;
    unsigned LastTime;
    unsigned RestTime; // How long the finger has rested, counted over the updates.
    float PinchLength, PinchX, PinchY;
    bool PinchMoved;
    bool HasTapped; // The last touch was a tap on the map.
    float TapX, TapY;
    unsigned TapTime;
};

#endif
