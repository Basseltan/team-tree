// Team-Tree base + LED post for the "Modern Christmas Tree Lamp"
// (makerworld 796415, vase-mode shade). Own design: only the mating
// dimensions of the original base are reused.
//
// Parts (select with -D 'part="..."'):
//   base     - foot with upside-down ESP32-C3 Super Mini, USB-C at the back,
//              BOOT / RST pressed from below with a ballpoint refill
//   post     - round foot + twisted blade carrying the WS2812B strip
//              (144/m, 12 mm). A 12 mm strip cannot be wound as a helix
//              around a thin post (it would have to bend across its width),
//              but it twists easily along its length.
//   wedge    - locks the front latch on posts printed before the latch lock
//              (see latch_lock()): pushed in between latch arm and post
//              socket after the board is in, so plugging in the USB cable
//              can't push the board against the arm and break it
//   collar_test - only the ledge + collar of the base, to check the fit
//                 in the shade before printing the whole base
//   assembly - preview with a dummy board and the post in place
//
// All dimensions in mm. Print base and post upright, no supports.

part = "assembly";
team_name = "TR-EDX2";   // engraved under the base, above "Team-Tree"

/* ---------- Mating dimensions (from the original 3MF) ---------- */
// The shade is printed in vase mode WITHOUT bottom layers: only the outer
// contour remains, a single 0.5 mm wall. Its bottom 9 mm are a band with
// shallow scallops (outer r 34.33 .. 35.1); the collar has to clear the
// scallop valleys on the inside of that wall.
// (If the shade is printed as a solid model instead, its bottom lip has an
// inner radius of 31.55 - set collar_ro = 31.3 then.)
tree_r      = 35.1;   // outer radius of the shade's bottom band (peaks)
tree_valley_r = 34.33; // outer radius in the scallop valleys
tree_wall   = 0.5;    // vase-mode line width
base_d      = 2 * (tree_r + 0.1);  // flush with the shade
ledge_z     = 18;     // height of the ledge the tree stands on
collar_h    = 6;      // centring collar reaching into the tree (band is 9 mm)
// Conical collar: the shade slides on until it wedges. A cylindrical slip fit
// (r 33.53) turned out far too loose, so the cone starts with a little
// interference at the ledge (the 0.5 mm vase wall flexes) and covers inner
// radii from collar_r_top to collar_r_bot.
collar_r_bot = tree_valley_r - tree_wall + 0.25;  // 34.08 at the ledge
collar_r_top = collar_r_bot - 1.2;                // 32.88 at the top
collar_ro   = collar_r_top;
collar_wall = 2;

/* ---------- Base ---------- */
wall     = 2.0;
floor_t  = 2.0;
chamfer  = 0.8;

/* ---------- ESP32-C3 Super Mini (measure your board!) ---------- */
pcb_l   = 22.52;   // along USB axis
pcb_w   = 18.0;
pcb_t   = 1.0;
usb_w   = 8.94;    // USB-C receptacle
usb_h   = 3.26;
usb_overhang = 1.84;  // receptacle sticks out over the PCB edge
// Buttons, measured on the COMPONENT side with USB-C pointing up:
//   *_from_left = left PCB edge -> button centre
//   *_from_usb  = USB-side PCB edge -> button centre
// (taken from a dimensioned vendor drawing, 46.8 px/mm)
boot_from_left = 6.13;
boot_from_usb  = 8.70;
rst_from_left  = 11.69;
rst_from_usb   = 8.70;
// Button height above the PCB. Rather too high than too low: a nub that
// presses BOOT permanently would put the ESP into download mode.
btn_h   = 2.2;
antenna_w = 7.0;   // ceramic antenna (6.6 mm) centred on the front edge, keep clear
press_d = 3.0;     // press holes for a ballpoint refill (refills are ~2.3-2.5 mm)

/* ---------- LED post ---------- */
// The strip sits towards the BACK of the shade and leans slightly forward,
// facing the front: the light then spreads more evenly over the shade.
// The socket can't move back (the board is there), so a slanted strut leads
// from the socket to the blade. Below the strip the strut is split; the
// wires drop straight down through that slot onto the board.
post_od     = 16;    // plug that sits in the socket
plug_h      = 10;    // socket is 8 deep
post_x      = 4;     // socket position (in front of the board)
num_leds    = 15;    // must match kNumLeds in include/Config.h
strip_w     = 12;
strip_len   = num_leds * 1000 / 144;   // 15 LEDs at 144/m = 104.2
strip_start = 30;    // bottom end of the strip (DIN) above the post bottom
// Gap between the blade's back and the shade's back wall. Measured against
// the inner envelope of the shade (the narrowest points of the tiers, from
// the 3MF): r ~34 at the strip bottom, r ~14.2 just below the strip top.
shade_r_bottom = 34.0;
shade_r_top    = 14.2;
gap_bottom  = 20;
gap_top     = 10;
blade_w     = strip_w + 2;
blade_t     = 3.5;
groove_d    = 0.6;   // shallow groove that keeps the strip centred
groove_w    = strip_w + 0.6;
blade_len   = strip_len + 3;
wire_slot_w = 9.8;   // slot in the strut below the pads (pads ~4 mm apart)

/* ---------- Derived ---------- */
R      = base_d / 2;
cav_r  = R - wall;
collar_ri = collar_ro - collar_wall;
// Back edge of the PCB: as far back as possible while the corner pocket
// still leaves >= 0.8 mm of outer wall.
pcb_x0 = -sqrt(R * R - pow(pcb_w / 2 + 0.4, 2)) + 0.8 + 0.4;
usb_mouth_x = pcb_x0 - usb_overhang;
pcb_x1 = pcb_x0 + pcb_l;                 // front edge
pcb_bot = floor_t + 5.0;                 // component side (facing down)
pcb_top = pcb_bot + pcb_t;
usb_zc  = pcb_bot - usb_h / 2;
// board flipped about its long axis: component-side "left" ends up at +y
function btn_pos(from_left, from_usb) = [pcb_x0 + from_usb, pcb_w / 2 - from_left];
boot_xy = btn_pos(boot_from_left, boot_from_usb);
rst_xy  = btn_pos(rst_from_left, rst_from_usb);

// blade position (base coordinates = shade coordinates in x)
back_x0   = -(shade_r_bottom - tree_wall - gap_bottom);   // blade back at strip bottom
back_x1   = -(shade_r_top - tree_wall - gap_top);         // ... at strip top
tilt      = asin((back_x1 - back_x0) / strip_len);        // forward lean
blade_x0  = back_x0 + blade_t / 2 - post_x;               // blade centre, post coords

$fn = 120;
eps = 0.01;

echo(str("blade lean = ", tilt, " deg, bottom centre x = ", blade_x0 + post_x));
echo(str("total height with collar = ", ledge_z + collar_h, " mm"));

/* ======================= Base ======================= */

module chamfered_cyl(r, h, c) {
  hull() {
    translate([0, 0, c]) cylinder(r = r, h = h - 2 * c);
    cylinder(r = r - c, h = h);
  }
}

module base_body() {
  chamfered_cyl(R, ledge_z, chamfer);
  // collar with lead-in chamfer
  translate([0, 0, ledge_z - eps]) hull() {
    cylinder(r1 = collar_r_bot, r2 = collar_r_top, h = collar_h - 0.6 + eps);
    cylinder(r = collar_r_top - 0.6, h = collar_h + eps);
  }
}

module cavity() {
  // main cavity, tapering to the collar so the inner step prints without support
  translate([0, 0, floor_t]) cylinder(r = cav_r, h = ledge_z - floor_t - 3);
  translate([0, 0, ledge_z - 3 - eps])
    cylinder(r1 = cav_r, r2 = collar_ri, h = (cav_r - collar_ri) + eps);
  translate([0, 0, floor_t]) cylinder(r = collar_ri, h = 100);
}

module rrect(size, r) {  // rounded rectangle in YZ, extruded along X
  hull() for (y = [-1, 1], z = [-1, 1])
    translate([0, y * (size[0] / 2 - r), z * (size[1] / 2 - r)])
      rotate([0, 90, 0]) cylinder(r = r, h = size[2], $fn = 32);
}

module usb_window() {
  // recess for the overmould of common USB-C cables, ends at the mouth
  translate([-R - 2, 0, usb_zc]) rrect([13.5, 8.5, usb_mouth_x + 0.2 + R + 2], 2.5);
  // passage for the plug / receptacle
  translate([usb_mouth_x - 0.1, -(usb_w / 2 + 0.4), usb_zc - usb_h / 2 - 0.4])
    cube([usb_overhang + 1, usb_w + 0.8, usb_h + 0.8]);
  // flat pocket inside the back wall for the PCB corners
  translate([pcb_x0 - 0.4, -(pcb_w / 2 + 0.4), pcb_bot - 0.3])
    cube([4, pcb_w + 0.8, pcb_t + 0.6]);
}

module board_holder() {
  rail_t = 1.2;
  // support under the USB receptacle (short, keeps the BOOT tongue free)
  translate([usb_mouth_x, -usb_w / 2, 0]) cube([usb_overhang + 3.5, usb_w, usb_zc - usb_h / 2]);
  // supports under the front corners, clear of the ceramic antenna and of
  // the latch slot in the floor
  for (s = [-1, 1])
    translate([pcb_x1 - 2.2, s > 0 ? antenna_w / 2 + 1 : -pcb_w / 2 + 0.3, 0])
      cube([1.6, pcb_w / 2 - 0.3 - antenna_w / 2 - 1, pcb_bot]);
  // side rails
  for (s = [-1, 1])
    translate([pcb_x0 + 3, s > 0 ? pcb_w / 2 + 0.25 : -pcb_w / 2 - 0.25 - rail_t, 0])
      cube([pcb_l - 6, rail_t, pcb_top + 0.8]);
  // tabs over the back edge (PCB slides under them), between the USB
  // shell and the 5V / pin-9 solder pads in the corners
  tab_y0 = usb_w / 2 + 1.0;
  tab_y1 = pcb_w / 2 - 2.3;
  for (s = [-1, 1])
    translate([pcb_x0 - 1.5, s > 0 ? tab_y0 : -tab_y1, pcb_top + 0.15])
      cube([2.5, tab_y1 - tab_y0, 1.4]);
  // ...and carry them down to the floor so they print without support
  for (s = [-1, 1])
    translate([pcb_x0 - 1.5, s > 0 ? tab_y0 : -tab_y1, 0])
      cube([1.1, tab_y1 - tab_y0, pcb_top + 1.55]);
  // guide tubes for the press holes (stop below the buttons)
  for (b = [boot_xy, rst_xy])
    translate([b[0], b[1], 0]) cylinder(d = press_d + 2, h = pcb_bot - btn_h - 0.8, $fn = 32);
}

// Front latch: a vertical snap hook bends across the print layers and broke.
// This arm stands on the build plate and is only anchored at one end, so it
// flexes sideways, i.e. along the layer lines, which PLA tolerates well.
latch_t   = 1.0;
latch_y0  = -pcb_w / 2 + 1.5;   // anchored end
latch_len = 13;
latch_x   = pcb_x1 + 0.15;
latch_h   = pcb_top + 1.55;

module front_latch() {
  // anchor pillar
  translate([latch_x, latch_y0 - 2, 0]) cube([latch_t + 1.5, 2, latch_h]);
  // arm
  translate([latch_x, latch_y0 - eps, 0]) cube([latch_t, latch_len + eps, latch_h]);
  // nose over the PCB with lead-in, on the free part of the arm
  translate([latch_x, latch_y0 + 4, pcb_top + 0.15]) hull() {
    cube([eps, latch_len - 4, 1.4]);
    translate([-0.8, 0, 0]) cube([0.8 + eps, latch_len - 4, 0.4]);
  }
}

module latch_slot() {
  // frees the arm from the floor; room for 0.8 mm deflection to the front
  translate([latch_x - 0.6, latch_y0, -1])
    cube([latch_t + 0.6 + 1.2, latch_len + 0.8, floor_t + 1 + eps]);
}

module post_socket() {
  translate([post_x, 0, 0]) difference() {
    cylinder(d = post_od + 5, h = floor_t + 8);
    translate([0, 0, floor_t]) cylinder(d = post_od + 0.4, h = 20);
    // wire slot towards the board
    translate([-post_od, -3, floor_t]) cube([post_od, 6, 20]);
  }
}

module labels() {
  // engraved underneath (mirrored so it reads correctly from below)
  translate([boot_xy[0], boot_xy[1] + 5, -eps])
    linear_extrude(0.5) mirror([0, 1, 0])
      text("BOOT", size = 3, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
  translate([rst_xy[0], rst_xy[1] - 4.8, -eps])
    linear_extrude(0.5) mirror([0, 1, 0])
      text("RST", size = 2.5, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
  translate([14, 0, -eps])
    linear_extrude(0.5) mirror([0, 1, 0]) {
      translate([0, 4]) text(team_name, size = 5.5, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
      translate([0, -4.5]) text("Team-Tree", size = 4.5, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
    }
}

module base() {
  difference() {
    union() {
      difference() { base_body(); cavity(); usb_window(); }
      // added after the window cut so the back tabs survive; clipped to
      // stay inside the outer skin
      intersection() {
        cylinder(r = R - 0.8, h = ledge_z);
        union() { board_holder(); post_socket(); }
      }
    }
    latch_slot();
    for (b = [boot_xy, rst_xy])  // press holes for a ballpoint refill
      translate([b[0], b[1], -1]) cylinder(d = press_d, h = 20, $fn = 32);
    labels();
  }
  front_latch();
}

module collar_test() {
  // ledge + collar only (~10 min print) to check the fit in the shade
  translate([0, 0, -(ledge_z - 2)]) intersection() {
    base();
    translate([0, 0, ledge_z - 2]) cylinder(r = R + 1, h = collar_h + 3);
  }
}

/* ======================= Latch wedge ======================= */

// The latch arm has to flex for snapping the board in, so on its own it is
// a weak stop: plugging in the USB cable pushes the board forward and broke
// it. The wedge fills the 2.5-2.8 mm gap between the arm and the socket (or
// the post's key) and turns the arm into a rigid stop. It hangs on the
// socket rim with a flange (the floor under the arm is slotted) and its
// socket side is a cone: it gets thicker towards the top, so pressing it
// in clamps it.
wedge_y0    = -6.5;
wedge_y1    = latch_y0 + latch_len - 2;   // ends short of the arm's free end
wedge_z0    = floor_t + 1;
socket_r    = (post_od + 5) / 2;
socket_top  = floor_t + 8;
wedge_x0    = latch_x + latch_t + 0.1;    // flat face against the arm
wedge_taper = 0.35;                        // extra clearance at the bottom
wedge_tab_h = 5;                           // grip to pull it out again

module wedge() {
  difference() {
    union() {
      // body
      translate([wedge_x0, wedge_y0, wedge_z0])
        cube([8, wedge_y1 - wedge_y0, socket_top - wedge_z0]);
      // flange on the socket rim
      translate([wedge_x0, wedge_y0, socket_top])
        cube([post_x - wedge_x0, wedge_y1 - wedge_y0, 1.2]);  // trimmed by the plug cut
      // grip tab
      translate([wedge_x0, -3, socket_top]) cube([1.6, 6, 1.2 + wedge_tab_h]);
    }
    // socket outside: cone, tight at the top, loose at the bottom
    translate([post_x, 0, wedge_z0 - eps])
      cylinder(r1 = socket_r + wedge_taper, r2 = socket_r, h = socket_top - wedge_z0 + 2 * eps);
    // post plug above the socket
    translate([post_x, 0, socket_top - eps]) cylinder(r = post_od / 2 + 0.3, h = 20);
    // the post's key, whose corners stick out of the socket a little
    translate([post_x - post_od / 2 - 2.3 - 0.25, -2.6 - 0.25, wedge_z0 - 1])
      cube([4, 5.2 + 0.5, socket_top - wedge_z0 + 1]);
  }
}

// Same job as the wedge, but part of the post (base coordinates): the post's
// key is extended to fill the gap behind the latch arm, so inserting the post
// locks the board. Bottom edge chamfered as lead-in.
lock_gap = 0.15;   // play between lock and latch arm

module latch_lock() {
  x0 = latch_x + latch_t + lock_gap;
  difference() {
    hull() {
      translate([x0 + 0.8, wedge_y0, floor_t]) cube([7 - 0.8, wedge_y1 - wedge_y0, eps]);
      translate([x0, wedge_y0, floor_t + 1.2]) cube([7, wedge_y1 - wedge_y0, socket_top - floor_t - 1.2]);
    }
    // socket wall (the lock reaches into the socket only through its slot)
    translate([post_x, 0, floor_t - 1]) difference() {
      cylinder(r = socket_r + 0.2, h = socket_top - floor_t + 1 + eps);
      translate([-socket_r - 1, -2.6, -1]) cube([socket_r + 1, 5.2, 20]);
    }
  }
}

/* ======================= LED post ======================= */

module blade_profile() {
  // groove for the strip on the +x face
  difference() {
    square([blade_t, blade_w], center = true);
    translate([blade_t / 2 - groove_d, -groove_w / 2]) square([groove_d + 1, groove_w]);
  }
}

// local frame of the blade: origin = centre of the strip's bottom end
module blade_frame() {
  translate([blade_x0, 0, strip_start]) rotate([0, tilt, 0]) children();
}

module post() {
  difference() {
    union() {
      // plug for the socket
      cylinder(d = post_od, h = plug_h + 2);
      // key in the socket's wire slot (-x), keeps the post from turning
      translate([-post_od / 2 - 2.3, -2.6, 0]) cube([4, 5.2, plug_h - 2]);
      // ...extended behind the base's latch arm
      translate([-post_x, 0, -floor_t]) latch_lock();
      // slanted strut from the plug back to the blade (~40 deg, prints
      // without support)
      hull() {
        translate([0, 0, plug_h]) cylinder(d = post_od, h = 2);
        blade_frame() translate([-blade_t / 2, -(blade_w + 4) / 2, -4]) cube([blade_t, blade_w + 4, 4]);
      }
      blade_frame() translate([0, 0, -1]) linear_extrude(blade_len + 1, convexity = 4) blade_profile();
    }
    // slot under the strip's end pads: the wires drop straight down to the board
    intersection() {
      blade_frame() translate([blade_t / 2 - groove_d - 0.3, -wire_slot_w / 2, -60])
        cube([60, wire_slot_w, 60 + eps]);
      translate([-50, -50, plug_h + 2]) cube([100, 100, 100]);
    }
  }
}

/* ======================= Preview ======================= */

module dummy_board() {
  color("RoyalBlue") translate([pcb_x0, -pcb_w / 2, pcb_bot]) cube([pcb_l, pcb_w, pcb_t]);
  color("Silver") translate([usb_mouth_x, -usb_w / 2, pcb_bot - usb_h]) cube([7.5, usb_w, usb_h]);
  for (b = [boot_xy, rst_xy])
    color("Black") translate([b[0] - 1.5, b[1] - 2, pcb_bot - btn_h]) cube([3, 4, btn_h]);
}

if (part == "base") base();
else if (part == "post") post();
else if (part == "collar_test") collar_test();
else if (part == "wedge")  // printed lying on the flat face that touches the arm
  rotate([0, -90, 0]) translate([-wedge_x0, 0, 0]) wedge();
else if (part == "section") {  // cut through the BOOT button, for checking
  difference() {
    union() { color("WhiteSmoke") base(); dummy_board(); }
    translate([-50, boot_xy[1], -1]) cube([100, 50, 50]);
  }
}
else {
  color("WhiteSmoke") base();
  dummy_board();
  color("Gold", 0.9) translate([post_x, 0, floor_t]) post();
}
