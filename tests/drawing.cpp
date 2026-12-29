#include "drawing.hpp"
#include <cassert>
#include <algorithm>
#include <sstream>

using namespace std;

int main() {
    Stroke c{{8,1},{5,0},{2,1},{0,3},{0,7},{2,9},{5,10},{8,9}};
    Stroke s{{8,1},{5,0},{2,1},{0,3},{2,4},{6,6},{8,7},{6,9},{3,10},{0,9}};
    Stroke bar{{0,0},{4,0},{8,0}}, stem{{4,0},{4,5},{4,10}};
    assert(recognize(c) == 'C');
    reverse(c.begin(), c.end());
    assert(recognize(c) == 'C');
    assert(recognize(s) == 'S');
    assert(recognize(bar, stem) == 'T');
    assert(recognize(stem, bar) == 'T');
    assert(recognize(bar, {{4,1},{4,2},{4,4}}) == 'T');
    Stroke joined{{0,0},{4,0},{8,0},{6,0},{4,0},{4,5},{4,10}};
    assert(recognize(joined) == 'T');
    reverse(joined.begin(), joined.end());
    assert(recognize(joined) == 'T');
    assert(recognize({{8,0},{4,0},{0,0},{2,0},{4,0},{4,5},{4,10}}) == 'T');
    assert(recognize({{0,0},{4,0},{8,0},{8,5},{8,10}}) == 0);
    assert(recognize(bar, {{4,-5},{4,0},{4,5}}) == 0);
    assert(recognize(bar) == 0);
    assert(recognize(stem) == 0);
    assert(recognize({{1,1},{2,2},{3,3},{4,4}}) == 0);
    assert(recognize({{0,0},{8,0},{8,8},{0,8},{0,0}}) == 0);
    assert(recognize(bar, {{7,0},{7,5},{7,10}}) == 0);
    assert(drawing_action('S').name == "launch-slack");
    assert(drawing_action('C').name == "https://chatgpt.com");
    assert(drawing_action('T').name == "desktop:org.gnome.Terminal");

    Drawing drawing({0, 1000, 0, 1000});
    ostringstream feedback;
    int64_t now = 0;
    auto send = [&](initializer_list<Contact> contacts, int64_t wait = 10000) {
        Frame frame;
        frame.count = contacts.size();
        copy(contacts.begin(), contacts.end(), frame.contacts.begin());
        frame.time_us = now += wait;
        return drawing.update(frame, feedback);
    };
    auto arm = [&] {
        assert(send({{1,400,400},{2,500,400},{3,600,400}}) == 0);
        assert(send({{1,400,400},{2,500,400}}, 400000) == 0);
        assert(send({}) == 0);
    };
    auto line = [&](const Stroke& points, int id) {
        for (auto point : points)
            assert(send({{id, 300+int(point.x*25), 300+int(point.y*25)}}) == 0);
        return send({});
    };
    assert(line(c, 4) == 0); // An ordinary unarmed swipe.
    assert(send({{1,400,400},{2,500,400},{3,600,400}}) == 0);
    assert(send({{1,400,510},{2,500,510},{3,600,510}}, 400000) == 0);
    assert(send({}) == 0);
    assert(line(c, 4) == 0); // A native three-finger swipe cannot arm drawing.
    arm();
    assert(line(c, 4) == 'C');
    assert(line(c, 5) == 0); // Each launch consumes one arming gesture.
    arm();
    assert(line(s, 4) == 'S');
    arm();
    assert(line(bar, 4) == 0);
    assert(line(stem, 5) == 'T');
    arm();
    assert(line(stem, 4) == 0);
    assert(line(bar, 5) == 'T');
    arm();
    assert(line(joined, 4) == 'T');
    arm();
    assert(send({{4,400,400}}) == 0);
    assert(send({{5,430,400}}) == 0);
    assert(line(c, 5) == 0); // A tracking ID change invalidates the stroke.
    arm();
    assert(send({{4,400,400}}, 2600000) == 0);
    assert(line(c, 4) == 0);
    arm();
    assert(send({{4,400,400},{5,500,400},{6,600,400},{7,700,400}}) == 0);
    assert(line(c, 4) == 0);
}
