#include "core/crop_shape.h"

#include <algorithm>
#include <cmath>

// Where a size-long stretch goes on an axis that's image long, when the
// drag made it start to start + length: against the side that didn't move,
// or around the middle, moved in from the image's edge, if neither did
static int place(int start, int length, int size, bool low_moves, bool high_moves, int image){
    int at = start;
    if (low_moves) at = start + length - size;
    else if (!high_moves) at = start + (length - size) / 2;
    return std::clamp(at, 0, image - size);
}

Rect hold_shape(Rect dragged, int sides, Rect shape, int image_w, int image_h, int min_size){
    if (shape.empty() || image_w <= 0 || image_h <= 0) return dragged;
    const double ratio = static_cast<double>(shape.w) / shape.h;
    const bool left = sides & CROP_LEFT, right = sides & CROP_RIGHT, top = sides & CROP_TOP, bottom = sides & CROP_BOTTOM;
    const bool across = left || right, down = top || bottom;

    double width = dragged.w;
    if (across && down) width = std::max(width, dragged.h * ratio);
    else if (down) width = dragged.h * ratio;
    width = std::max({width, static_cast<double>(min_size), min_size * ratio});

    // No further than the image goes from the side that stays
    const int room_w = left ? dragged.x + dragged.w : right ? image_w - dragged.x : image_w;
    const int room_h = top ? dragged.y + dragged.h : bottom ? image_h - dragged.y : image_h;
    width = std::min({width, static_cast<double>(room_w), room_h * ratio});

    const int w = std::clamp(static_cast<int>(std::lround(width)), 1, image_w);
    const int h = std::clamp(static_cast<int>(std::lround(width / ratio)), 1, image_h);
    return {place(dragged.x, dragged.w, w, left, right, image_w), place(dragged.y, dragged.h, h, top, bottom, image_h), w, h};
}
