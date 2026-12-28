// How a hanging wire is bent (docs/design/power-wires.md): the world position offset of M_PowerWire. The straight tube is let
// down by its sag along a parabola, the whole curve is pushed out of its plane by the wind (tan = drag / weight, as
// wireBlowAngle in WireRope.cpp) and swings about that like a pendulum 0.8 of its sag long. Far off it is kept a third of a
// pixel thick, so that it neither flickers nor vanishes.
// In: UV (x along 0..1), P and O (this point and the wire's start, world cm), N (vertex normal), Side (across the wire, level),
//     Cam, Fov (radians), Screen (pixels), T, A and B (MPC_Wind), Sag (cm), Sway, Seed.
float s = 4.0 * UV.x * (1.0 - UV.x);
float2 dir = A.xy;
float2 off = float2(-dir.y, dir.x);
float g = saturate(0.5 + 0.5 * sin(dot(O.xy, dir) * B.x - A.w + 0.8 * sin(dot(O.xy, off) * B.x * 0.37)));
g = g * g * g;
float3 side = normalize(Side + float3(0.0001, 0.0, 0.0));
float speed = 6.0 * A.z * (1.0 + B.y * g) * dot(dir, side.xy);
float blow = atan(0.001062 * speed * abs(speed));
float rate = sqrt(9.81 / (0.8 * max(Sag * 0.01, 0.02)));
float ph = Seed * 6.2832;
float swing = 0.7 * sin(T * rate + ph) + 0.3 * sin(T * rate * 0.71 + ph * 2.3);
float angle = (blow + (abs(blow) * 0.35 + 0.012 * saturate(A.z)) * swing) * Sway;
float3 bent = side * (sin(angle) * Sag * s) - float3(0.0, 0.0, 1.0) * (cos(angle) * Sag * s);
// A slow ripple running through it, as real lines show in a steady breeze.
bent.z += 0.03 * Sag * Sway * saturate(A.z) * sin(UV.x * 6.2832) * sin(T * rate * 2.0 + ph);
float pixel = length(P + bent - Cam) * 2.0 * tan(0.5 * Fov.y) / max(Screen.y, 1.0);
float grow = clamp(0.35 * pixel - WIRE_RADIUS, 0.0, 5.0);
return bent + N * grow;
