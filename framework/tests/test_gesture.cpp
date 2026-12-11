// Short and held presses, a joystick as four buttons (control/gesture.h).
#include "control/gesture.h"
#include "test.h"

TEST(gesture_a_press_is_short_or_held_never_both) {
    gst_press_t p = {};
    CHECK(!gst_held(&p, 5000, 500) && gst_up(&p, 0) == GST_NONE);           // nothing down (control 0 is one like the others)
    gst_down(&p, 0, 1000);
    CHECK(!gst_held(&p, 990, 500));                                         // the step's time a little older than the press
    CHECK(!gst_held(&p, 1499, 500));
    CHECK(gst_up(&p, 3) == GST_NONE && gst_up(&p, 0) == GST_SHORT && gst_up(&p, 0) == GST_NONE);    // another control's release is not its own
    CHECK(!gst_held(&p, 9000, 500));
    gst_down(&p, 7, 2000);
    CHECK(gst_held(&p, 2500, 500) && !gst_held(&p, 2510, 500));             // once
    CHECK(gst_up(&p, 7) == GST_LONG);
    gst_down(&p, 7, 3000);
    CHECK(gst_up(&p, 7) == GST_SHORT);                                      // nobody asked for the long one: short, however long it took
    gst_down(&p, 7, 0xFFFFFF00u);                                           // the clock wraps around
    CHECK(!gst_held(&p, 0x10u, 500) && gst_held(&p, 0xF4u, 500));
}

TEST(gesture_a_stick_points_where_it_is_pushed_most) {
    CHECK(gst_stick_dir(0, 0, 200) == GST_CENTRE && gst_stick_dir(200, -200, 200) == GST_CENTRE);
    CHECK(gst_stick_dir(-201, 0, 200) == GST_LEFT && gst_stick_dir(201, 0, 200) == GST_RIGHT);
    CHECK(gst_stick_dir(0, -201, 200) == GST_UP && gst_stick_dir(0, 201, 200) == GST_DOWN);
    CHECK(gst_stick_dir(300, -301, 200) == GST_UP && gst_stick_dir(-301, 300, 200) == GST_LEFT);
    CHECK(gst_stick_dir(300, 300, 200) == GST_RIGHT);                       // a tie: the X axis
}

TEST(gesture_a_stick_held_repeats) {
    gst_stick_t s = {};
    CHECK(!gst_stick_move(&s, GST_CENTRE, 0, 400) && !gst_stick_repeat(&s, 5000, 140));
    CHECK(gst_stick_move(&s, GST_DOWN, 1000, 400) && s.dir == GST_DOWN && !gst_stick_move(&s, GST_DOWN, 1100, 400));
    CHECK(!gst_stick_repeat(&s, 1399, 140) && gst_stick_repeat(&s, 1400, 140));
    CHECK(!gst_stick_repeat(&s, 1539, 140) && gst_stick_repeat(&s, 1545, 140) && !gst_stick_repeat(&s, 1684, 140) && gst_stick_repeat(&s, 1685, 140));
    CHECK(gst_stick_move(&s, GST_LEFT, 1700, 400) && !gst_stick_repeat(&s, 2099, 140));     // another direction: the first wait again
    CHECK(gst_stick_move(&s, GST_CENTRE, 2100, 400) && !gst_stick_repeat(&s, 9000, 140));
}
