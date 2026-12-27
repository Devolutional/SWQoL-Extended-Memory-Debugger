//! Where a weapon on a spawned vehicle would hit: the shell's flight, tick by tick, the way the
//! game works it out. Everything is read, nothing is fired.

use super::game;
use super::world::{copy, peek};
use crate::link;

const DEFINITION_KIND: usize = 0x2938;
const DEFINITION_CALIBRE: usize = 0x293C;
pub const TYPE_WEAPON: i32 = 44;
const KIND_GUN: i32 = 2;
const KIND_LAUNCHER: i32 = 6;
const COMPONENT_MUZZLE: usize = 0x378; // metres along the barrel, extensions included
const COMPONENT_SPREAD: usize = 0x37C; // what the barrel leaves of the gun's spread
const COMPONENT_AMMO: usize = 0x3EC;
const COMPONENT_LOADED: usize = 0x3F0;
const COMPONENT_FUSE: usize = 0x1A0; // seconds, from the logic input
const EXPLOSIVE: usize = 1;
const FRAGMENTATION: usize = 2;

const ROW: usize = 0x34;
const GUN_SHOT: usize = 0x04;
const GUN_SPEED: usize = 0x24;
const GUN_SPREAD: usize = 0x30;
const SHOT_LIFE: usize = 0x04;
const SHOT_KEEP: usize = 0x0C;
const GUNS: usize = 7;
const SHOTS: usize = 15;

const NAMES: [&str; 8] = [
    "Machine gun",
    "Light autocannon",
    "Rotary autocannon",
    "Heavy autocannon",
    "Battle cannon",
    "Artillery cannon",
    "Bertha cannon",
    "Rocket",
];
const AMMO: [&str; 5] = ["kinetic", "high explosive", "fragmentation", "armor piercing", "incendiary"];

/// The game's own numbers, looked up once: modded values count as long as they are in the tables.
#[derive(Clone, Copy)]
pub struct Tables {
    guns: usize,
    shots: usize,
}

impl Tables {
    pub fn find() -> Option<Self> {
        let base = unsafe { winapi::um::libloaderapi::GetModuleHandleA(std::ptr::null()) } as usize;
        let header = base + peek::<u32>(base + 0x3C)? as usize;
        let sections = header + 0x18 + usize::from(peek::<u16>(header + 0x14)?);
        let (mut guns, mut shots) = (None, None);
        for index in 0..usize::from(peek::<u16>(header + 6)?) {
            let section = sections + index * 0x28;
            let [size, start] = peek::<[u32; 2]>(section + 8)?.map(|v| v as usize);
            let code = peek::<u32>(section + 0x24)? & 0x2000_0000 != 0;
            if code || size < 0x1000 || size > 64 << 20 {
                continue;
            }
            let mut data = vec![0u8; size];
            if !copy(base + start, &mut data) {
                continue;
            }
            let int = |at: usize| i32::from_le_bytes(data[at..at + 4].try_into().unwrap());
            let float = |at: usize| f32::from_le_bytes(data[at..at + 4].try_into().unwrap());
            let rows = |at: usize, count: usize, good: &dyn Fn(usize) -> bool| {
                #[allow(clippy::cast_possible_wrap, clippy::cast_possible_truncation)]
                (0..count).all(|i| int(at + i * ROW) == i as i32 && good(at + i * ROW))
            };
            for at in (0..size.saturating_sub(SHOTS * ROW)).step_by(4) {
                if int(at) != 0 || int(at + ROW) != 1 || int(at + 2 * ROW) != 2 {
                    continue;
                }
                if guns.is_none()
                    && rows(at, GUNS, &|row| {
                        (50.0..=5000.).contains(&float(row + GUN_SPEED)) && (1..32).contains(&int(row + GUN_SHOT))
                    })
                {
                    guns = Some(base + start + at);
                } else if shots.is_none()
                    && rows(at, SHOTS, &|row| {
                        (0.5..=1.).contains(&float(row + SHOT_KEEP)) && (1..100_000).contains(&int(row + SHOT_LIFE))
                    })
                {
                    shots = Some(base + start + at);
                }
            }
        }
        Some(Self { guns: guns?, shots: shots? })
    }
}

#[derive(Clone)]
pub struct Weapon {
    pub name: String,
    /// World coordinates, metres and metres per second.
    pub muzzle: [f64; 3],
    pub velocity: [f64; 3],
    pub loaded: bool,
    /// Largest deviation to one side, radians.
    pub spread: f64,
    /// Which row of the game's table of projectiles.
    kind: usize,
    keep: f64,
    life: u32,
    /// Seconds until the fuse sets it off, if one is set.
    fuse: Option<f64>,
    /// The motor of a rocket pushes this way.
    motor: Option<[f64; 3]>,
}

/// Whether a definition is a weapon that fires. Barrels, belts and drums are not.
pub fn fires(definition: usize) -> bool {
    peek::<i32>(definition + game::DEFINITION_TYPE) == Some(TYPE_WEAPON)
        && matches!(peek::<i32>(definition + DEFINITION_KIND), Some(KIND_GUN | KIND_LAUNCHER))
}

/// `to_world` turns voxels of the body into metres in the world, `moving` is the body's speed.
pub fn read(
    tables: Tables,
    component: usize,
    definition: usize,
    to_world: &dyn Fn([f64; 3]) -> [f64; 3],
    moving: [f64; 3],
) -> Option<Weapon> {
    let launcher = peek::<i32>(definition + DEFINITION_KIND)? == KIND_LAUNCHER;
    let calibre = usize::try_from(peek::<i32>(definition + DEFINITION_CALIBRE)?).ok()?;
    let (name, kind, speed, spread) = if launcher {
        (NAMES[7], if calibre == 3 { 11 } else { 10 }, 50., 0.015)
    } else {
        let row = tables.guns + calibre * ROW;
        if calibre >= GUNS {
            return None;
        }
        let barrel = f64::from(peek::<f32>(component + COMPONENT_SPREAD)?);
        (
            NAMES[calibre],
            usize::try_from(peek::<i32>(row + GUN_SHOT)?).ok()?,
            f64::from(peek::<f32>(row + GUN_SPEED)?),
            f64::from(peek::<f32>(row + GUN_SPREAD)?) * barrel * 0.25,
        )
    };
    if kind >= SHOTS {
        return None;
    }
    let row = tables.shots + kind * ROW;
    let position = peek::<[i32; 3]>(component + 0x18)?.map(f64::from);
    let [right, up, forward] = game::radar_axes(peek(component + 0x30)?, peek(definition + game::DEFINITION_MIRROR)?, false);
    let _ = right;
    let length = f64::from(peek::<f32>(component + COMPONENT_MUZZLE)?).clamp(0., 60.) - if launcher { 0. } else { 0.05 };
    let lower = if calibre == 0 && !launcher { -0.03 } else { 0. };
    let at = |along: f64, down: f64| -> [f64; 3] {
        to_world(std::array::from_fn(|i| position[i] + (up[i] * along + forward[i] * down) / game::VOXEL))
    };
    let muzzle = at(length, lower);
    let ahead = at(length + 1., lower);
    let aim: [f64; 3] = std::array::from_fn(|i| ahead[i] - muzzle[i]);
    let ammo = usize::try_from(peek::<i32>(component + COMPONENT_AMMO)?).unwrap_or(99);
    // As in the game: high explosive only has a fuse from the heavy autocannon up.
    let fused = !launcher && (ammo == FRAGMENTATION || ammo == EXPLOSIVE && calibre >= 3);
    let fuse = peek::<f32>(component + COMPONENT_FUSE).map(f64::from).filter(|fuse| fused && *fuse > 0.);
    let loaded = peek::<i32>(component + COMPONENT_LOADED)? > 0;
    let ammo = AMMO.get(ammo).copied().unwrap_or("other");
    Some(Weapon {
        name: format!("{name}, {}", if loaded { ammo } else { "nothing loaded" }),
        muzzle,
        velocity: std::array::from_fn(|i| aim[i] * speed + moving[i]),
        loaded,
        spread,
        kind,
        keep: f64::from(peek::<f32>(row + SHOT_KEEP)?),
        life: u32::try_from(peek::<i32>(row + SHOT_LIFE)?).ok()?.min(3600),
        fuse,
        motor: launcher.then_some(aim),
    })
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum End {
    Sea,
    Fuse,
    /// Too slow or too old.
    Vanished,
}

pub struct Path {
    /// World coordinates with the time in seconds.
    pub points: Vec<([f64; 3], f64)>,
    /// Speed at the end, metres per second.
    pub speed: f64,
    pub end: End,
    pub top: f64,
}

impl Weapon {
    /// Flies the shell. Wind only counts when the debugger sends it.
    pub fn path(&self) -> Path {
        let [wind_x, wind_z] = link::wind().unwrap_or([0.; 2]).map(f64::from);
        let push = 1. - ((self.keep - 0.91) / 0.1).clamp(0., 1.);
        let light = self.kind < 10; // machine gun and autocannon rounds end below 50 m/s
        let (mut p, mut v) = (self.muzzle, self.velocity);
        let mut points = vec![(p, 0.)];
        let mut top = p[1];
        let started_above = p[1] > 0.;
        let mut end = End::Vanished;
        let mut motor = self.motor;
        for tick in 1..=self.life {
            let step = v.map(|v| v / 60.);
            let before = p;
            if let Some(way) = &mut motor {
                // The nose slowly follows the flight, the motor burns for a second.
                let speed = v.iter().map(|v| v * v).sum::<f64>().sqrt().max(1e-9);
                *way = std::array::from_fn(|i| way[i] + 0.01 * v[i] / speed);
                let length = way.iter().map(|v| v * v).sum::<f64>().sqrt();
                *way = way.map(|v| v / length);
            }
            v[0] += wind_x / 60. * push;
            v[2] += wind_z / 60. * push;
            if let Some(way) = motor.filter(|_| tick <= 60) {
                v = std::array::from_fn(|i| v[i] + 10. * way[i]);
            }
            for i in 0..3 {
                p[i] += step[i];
            }
            let thin = 138_750. / (p[1] + 138_750.);
            v[1] -= 0.5 * thin * thin;
            v = v.map(|v| v * self.keep);
            top = top.max(p[1]);
            let time = f64::from(tick) / 60.;
            if started_above && p[1] <= 0. {
                let t = before[1] / (before[1] - p[1]);
                points.push((std::array::from_fn(|i| before[i] + (p[i] - before[i]) * t), time));
                end = End::Sea;
                break;
            }
            if self.fuse.is_some_and(|fuse| time >= fuse) {
                points.push((p, time));
                end = End::Fuse;
                break;
            }
            let slow = light && v.iter().map(|v| v * v).sum::<f64>() < 2500.;
            // Straight at first, so a few points do; the drop needs more of them.
            if slow || tick <= 6 || tick % 6 == 0 || tick == self.life {
                points.push((p, time));
            }
            if slow {
                break;
            }
        }
        Path { points, speed: v.iter().map(|v| v * v).sum::<f64>().sqrt(), end, top }
    }
}
