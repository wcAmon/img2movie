// path.glsl 的 trace、occluded 在 Mac 上的內容（tools/msl.cmake 只拿大括號裡面的，第一行照 spirv-cross 產生的）。改了 path.glsl 的這兩個函式，這裡要一起改。
#include <metal_stdlib>
#include <metal_raytracing>
using namespace metal;
using namespace metal::raytracing;
struct HitI { short ok; float t; uint inst, prim; float2 bc; short front; float4x3 o2w; };

HitI trace(float3 o, float3 d, float tmax, uint mask, raytracing::acceleration_structure<raytracing::instancing> tlas)
{
    raytracing::intersector<raytracing::instancing, raytracing::triangle_data, raytracing::world_space_data> I;
    I.assume_geometry_type(raytracing::geometry_type::triangle);
    I.force_opacity(raytracing::forced_opacity::opaque);
    auto r = I.intersect(ray(o, d, 0.0, tmax), tlas, mask);
    HitI h;
    h.ok = short(r.type != raytracing::intersection_type::none);
    if (bool(h.ok))
    {
        h.t = r.distance;
        h.inst = r.user_instance_id;
        h.prim = r.primitive_id;
        h.bc = r.triangle_barycentric_coord;
        h.front = short(r.triangle_front_facing);
        h.o2w = r.object_to_world_transform;
    }
    return h;
}

bool occluded(float3 o, float3 d, float tmax, raytracing::acceleration_structure<raytracing::instancing> tlas)
{
    raytracing::intersector<raytracing::instancing> I;
    I.assume_geometry_type(raytracing::geometry_type::triangle);
    I.force_opacity(raytracing::forced_opacity::opaque);
    I.accept_any_intersection(true);
    return I.intersect(ray(o, d, 0.0, tmax), tlas, 2u).type != raytracing::intersection_type::none;
}
