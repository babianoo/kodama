#pragma once

#include "core/image.h"

// The sides of a crop a drag moves, as bits: a corner is two of them
enum CropSide { CROP_LEFT = 1, CROP_RIGHT = 2, CROP_TOP = 4, CROP_BOTTOM = 8 };

// The crop a drag makes while Shift holds its shape: dragged is what it
// would be without, sides are the ones the drag moves, and shape is the
// width and height whose proportions it keeps.
//
// A corner grows the crop from the opposite one, as far as the mouse went in
// the direction it went furthest. A side grows it from the opposite side,
// and evenly above and below, or left and right. Either way it stays in an
// image_w x image_h image, and at least min_size wide and high if there's
// room for that.
Rect hold_shape(Rect dragged, int sides, Rect shape, int image_w, int image_h, int min_size);
