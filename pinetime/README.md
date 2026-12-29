# Linking BloodTime into InfiniTime

Build both ARM objects with `make pinetime` from the repository root.
Use a separate InfiniTime checkout with an LVGL 7 display and the standard
PineTime 240 × 240 swapped RGB565 configuration.

1. Add `build/row.o` and `build/atlas.o` to the MCUBoot application target.
   Include the `include/` and `pinetime/` directories. Leave bootloader,
   recovery and linker partitions unchanged.
2. Create a persistent `BloodTime::Frame frame {}` and a full-screen LVGL
   object owned by the watch face. Set its user data to `&frame` and its
   design callback to `BloodTime::Draw`. Keep the object at (0, 0).
3. Populate a fresh `BloodTime::Frame next {}` on the display task. Supply
   local seconds since midnight, the local date as YYYYMMDD, Unix seconds
   for now and the event start, monotonic milliseconds, temperature in
   hundredths of a degree Celsius and the [status bits](../include/face.h).
   Copy at most 32 printable ASCII bytes into `title` and set `length`.
   Use start zero for no event. Keep the clock and meeting source in the
   host. No meeting service is required to show the time or weather.
4. Call `BloodTime::Update(canvas, frame, next)` at creation and every
   125 ms while visible. Delete the refresh task and the object before
   destroying the frame. The draw function expects an untransformed object
   and LVGL's ordinary rectangular draw buffer.
5. Build the application with the InfiniTime release toolchain. Check the
   memory map, inspect the DFU contents and test the linked ELF before OTA.

The portable adapter does not depend on a particular private agenda service
or replace any stock watch face by itself. The recorded hardware build used
an InfiniTime 1.16.0 development checkout with a custom watch-face slot.
The desktop SDL host and the ARM kernel use different paths for shading.
The ARM kernel approximates curved edges and acceleration in fixed point.

## Verification

`make test-pinetime` compares the Thumb-2 kernel with a native build of
the same Blood function across six complete frames and 144 clipped spans.
It also checks guard bytes, callee-saved registers, stack restoration,
invalid inputs and motion below the digits. With the matching atlas and
reference binary still in `build/`, run the same tests on the unstripped
InfiniTime executable from the repository root.

```sh
python3 tests/scanline.py /path/to/pinetime-mcuboot-app-1.16.0.out
```

This runs the linked renderer in Unicorn. It does not boot the RTOS or
exercise the display bus, BLE stack, battery or touch controller.
