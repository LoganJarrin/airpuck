"""Small solid-modelling helpers on top of manifold3d (mesh CSG), plus STL export and a
dependency-free preview renderer. Units are millimetres; z is up."""
from __future__ import annotations

import math
import struct
from pathlib import Path

import numpy as np
from manifold3d import CrossSection, Manifold
from PIL import Image, ImageDraw

SEGMENTS = 160


def box(x0: float, y0: float, z0: float, x1: float, y1: float, z1: float) -> Manifold:
    return Manifold.cube([x1 - x0, y1 - y0, z1 - z0]).translate([x0, y0, z0])


def cyl(radius: float, z0: float, z1: float, at: tuple[float, float] = (0.0, 0.0),
        top_radius: float | None = None, segments: int = SEGMENTS) -> Manifold:
    """Vertical cylinder (or cone frustum when top_radius is given)."""
    top = radius if top_radius is None else top_radius
    return Manifold.cylinder(z1 - z0, radius, top, segments).translate([at[0], at[1], z0])


def ring(r_out: float, r_in: float, z0: float, z1: float) -> Manifold:
    return cyl(r_out, z0, z1) - cyl(r_in, z0 - 0.01, z1 + 0.01)


def prism(points: list[tuple[float, float]], z0: float, z1: float) -> Manifold:
    """Extrude an xy polygon between two heights."""
    return CrossSection([points]).extrude(z1 - z0).translate([0, 0, z0])


def wedge(a0_deg: float, a1_deg: float, radius: float, z0: float, z1: float) -> Manifold:
    """Pie slice between two angles (counter-clockwise from +x), used to cut gaps in rings."""
    steps = max(2, int(abs(a1_deg - a0_deg) / 3) + 1)
    points = [(0.0, 0.0)]
    for i in range(steps + 1):
        angle = math.radians(a0_deg + (a1_deg - a0_deg) * i / steps)
        points.append((radius * math.cos(angle), radius * math.sin(angle)))
    return prism(points, z0, z1)


def radial_box(angle_deg: float, r0: float, r1: float, width: float, z0: float, z1: float) -> Manifold:
    """Box lying along a radius: from r0 to r1, `width` wide, rotated to `angle_deg`."""
    return box(r0, -width / 2, z0, r1, width / 2, z1).rotate([0, 0, angle_deg])


def y_prism(profile_yz: list[tuple[float, float]], x0: float, x1: float) -> Manifold:
    """Extrude a (y, z) profile along x."""
    solid = CrossSection([profile_yz]).extrude(x1 - x0)          # profile in xy, extruded along z
    # map (px, py, pz) -> (pz, px, py): the profile's first axis becomes y, second z, extrusion x
    return solid.transform([[0, 0, 1, x0], [1, 0, 0, 0], [0, 1, 0, 0]])


def union(parts: list[Manifold]) -> Manifold:
    result = parts[0]
    for part in parts[1:]:
        result = result + part
    return result


def overlap(a: Manifold, b: Manifold) -> float:
    """Shared volume of two solids in mm^3."""
    return (a ^ b).volume()


# ---- export ------------------------------------------------------------------------
def triangles(solid: Manifold) -> np.ndarray:
    mesh = solid.to_mesh()
    verts = np.asarray(mesh.vert_properties, dtype=np.float64)[:, :3]
    return verts[np.asarray(mesh.tri_verts, dtype=np.int64)]          # (n, 3, 3)


def write_stl(solid: Manifold, path: Path) -> None:
    tris = triangles(solid).astype(np.float32)
    normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    lengths = np.linalg.norm(normals, axis=1, keepdims=True)
    normals = np.divide(normals, lengths, out=np.zeros_like(normals), where=lengths > 0)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("wb") as handle:
        handle.write(path.stem.encode()[:80].ljust(80, b" "))
        handle.write(struct.pack("<I", len(tris)))
        for normal, tri in zip(normals, tris):
            handle.write(struct.pack("<12fH", *normal, *tri.reshape(9), 0))


# ---- preview -------------------------------------------------------------------------
def render(parts: list[tuple[Manifold, tuple[int, int, int]]], path: Path, azimuth: float = -60.0,
           elevation: float = 28.0, size: int = 1100, cut: tuple[tuple[float, float, float], float] | None = None,
           ) -> None:
    """Flat-shaded orthographic preview (painter's algorithm). `cut` = (normal, offset) keeps the
    half-space normal . p >= offset, to show a section."""
    az, el = math.radians(azimuth), math.radians(elevation)
    forward = np.array([math.cos(el) * math.cos(az), math.cos(el) * math.sin(az), -math.sin(el)])
    right = np.cross(forward, [0, 0, 1.0])
    right /= np.linalg.norm(right)
    up = np.cross(right, forward)
    light = np.array([-0.35, -0.45, 0.82])
    light /= np.linalg.norm(light)
    polys = []
    for solid, colour in parts:
        if cut is not None:
            solid = solid.trim_by_plane(list(cut[0]), cut[1])
        if solid.is_empty():
            continue
        tris = triangles(solid.refine_to_length(2.5))   # small facets sort correctly by depth
        normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        lengths = np.linalg.norm(normals, axis=1, keepdims=True)
        normals = np.divide(normals, lengths, out=np.zeros_like(normals), where=lengths > 0)
        facing = normals @ forward < 0                                   # drop back faces
        shade = 0.42 + 0.58 * np.clip(normals @ light, 0, 1)
        depth = tris.mean(axis=1) @ forward
        px = tris @ right
        py = tris @ up
        for i in np.nonzero(facing)[0]:
            polys.append((depth[i], px[i], py[i], tuple(int(c * shade[i]) for c in colour)))
    if not polys:
        return
    all_x = np.concatenate([p[1] for p in polys])
    all_y = np.concatenate([p[2] for p in polys])
    scale = (size - 60) / max(all_x.max() - all_x.min(), all_y.max() - all_y.min())
    cx, cy = (all_x.max() + all_x.min()) / 2, (all_y.max() + all_y.min()) / 2
    image = Image.new("RGB", (size, size), (246, 246, 244))
    draw = ImageDraw.Draw(image)
    for _depth, xs, ys, colour in sorted(polys, key=lambda p: -p[0]):
        draw.polygon([(size / 2 + (x - cx) * scale, size / 2 - (y - cy) * scale) for x, y in zip(xs, ys)],
                     fill=colour)
    path.parent.mkdir(parents=True, exist_ok=True)
    image.save(path)
