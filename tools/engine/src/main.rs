// Looks into the two engines, to carry a replaced function from Gothic II over to Gothic I.
//   engine map                    every engine address in src\ with its name, and the address of the same name in Gothic I
//   engine dis g1|g2 ADDR [N]     machine code from an address: N instructions, default until the end of the function
//   engine find g1|g2 TEXT        symbols whose name contains the text
//   engine slots g1|g2 TABLE FROM TO   a part of a table of virtual functions
//   engine refs g1|g2 ADDR        calls, jumps and pointers to an address
//   engine rank g1|g2 BUILD DUMP...   where the time goes, from dumps of the profiler (BUILD = build or build-g1)
//   engine same DIR DIR           compares two saves of Gothic I
//   engine fields CLASS...        the fields of a class in both engines
// GOTHIC1_EXE and GOTHIC2_EXE name the game files.
use iced_x86::{Decoder, DecoderOptions, Formatter, Instruction, IntelFormatter, Mnemonic, OpKind};
use std::collections::{BTreeMap, HashMap};
use std::{env, fs};
mod fields;
mod rank;
mod same;

struct Image {
    base: u32,
    bytes: Vec<u8>,
    code: (u32, u32),
}

impl Image {
    fn load(path: &str) -> Image {
        let f = fs::read(path).unwrap_or_else(|e| panic!("{path}: {e}"));
        let u32_at = |o: usize| u32::from_le_bytes(f[o..o + 4].try_into().unwrap());
        let u16_at = |o: usize| u16::from_le_bytes(f[o..o + 2].try_into().unwrap());
        let pe = u32_at(0x3C) as usize;
        let sections = u16_at(pe + 6) as usize;
        let table = pe + 24 + u16_at(pe + 20) as usize;
        let base = u32_at(pe + 52);
        let mut bytes = vec![0u8; u32_at(pe + 80) as usize];
        let mut code = (0, 0);
        for i in 0..sections {
            let s = table + i * 40;
            let (vsize, va, raw, at) = (u32_at(s + 8), u32_at(s + 12) as usize, u32_at(s + 16) as usize, u32_at(s + 20) as usize);
            let n = raw.min(f.len().saturating_sub(at)).min(bytes.len() - va);
            bytes[va..va + n].copy_from_slice(&f[at..at + n]);
            if i == 0 {
                code = (base + va as u32, base + va as u32 + vsize);
            }
        }
        Image { base, bytes, code }
    }
    fn at(&self, a: u32) -> &[u8] {
        &self.bytes[(a - self.base) as usize..]
    }
}

fn game(which: &str) -> (Image, BTreeMap<u32, String>) {
    let home = env::var("USERPROFILE").unwrap_or_default();
    let (var, exe, api) = if which == "g1" {
        ("GOTHIC1_EXE", "gothic1-test/System/GothicMod.exe", "Gothic_I_Classic")
    } else {
        ("GOTHIC2_EXE", "gothic2-test/System/Gothic2.exe", "Gothic_II_Addon")
    };
    let path = env::var(var).unwrap_or(format!("{home}/{exe}"));
    (Image::load(&path), names(api))
}

fn names(api: &str) -> BTreeMap<u32, String> {
    let raw = fs::read(format!("deps/gothic-api/ZenGin/{api}/Names.txt")).expect("run it from the root of the repository");
    let mut out = BTreeMap::new();
    for line in String::from_utf8_lossy(&raw).lines() {
        // an address somewhere in the line, the rest is the name
        let Some(i) = line.find("0x") else { continue };
        let hex: String = line[i + 2..].chars().take_while(|c| c.is_ascii_hexdigit()).collect();
        let Ok(a) = u32::from_str_radix(&hex, 16) else { continue };
        let name = format!("{}{}", &line[..i], &line[i + 2 + hex.len()..]);
        out.insert(a, name.trim().trim_matches(|c: char| c == ';' || c == ',' || c == '=' || c.is_whitespace()).to_string());
    }
    out
}

fn parse(s: &str) -> u32 {
    u32::from_str_radix(s.trim_start_matches("0x"), 16).expect("address")
}

fn dis(which: &str, at: u32, count: usize) {
    let (img, sym) = game(which);
    let mut dec = Decoder::with_ip(32, img.at(at), at as u64, DecoderOptions::NONE);
    let mut fmt = IntelFormatter::new();
    let mut ins = Instruction::default();
    let end = sym.range(at + 1..).next().map(|x| *x.0).unwrap_or(u32::MAX);
    println!("{}", sym.get(&at).map(|s| s.as_str()).unwrap_or("?"));
    let mut n = 0;
    while dec.can_decode() && if count == 0 { dec.ip() < end as u64 } else { n < count } {
        dec.decode_out(&mut ins);
        n += 1;
        let mut text = String::new();
        fmt.format(&ins, &mut text);
        let mut note = String::new();
        for i in 0..ins.op_count() {
            let v = match ins.op_kind(i) {
                OpKind::NearBranch32 => ins.near_branch32(),
                OpKind::Immediate32 => ins.immediate32(),
                OpKind::Memory if ins.memory_displacement32() > 0x400000 => ins.memory_displacement32(),
                _ => continue,
            };
            if let Some(s) = sym.get(&v) {
                note = format!("   ; {s}");
            }
        }
        println!("{:08X}  {text}{note}", ins.ip32());
        if count == 0 && ins.mnemonic() == Mnemonic::Int3 {
            break;
        }
    }
}

fn refs(which: &str, to: u32) {
    let (img, sym) = game(which);
    let owner = |a: u32| sym.range(..=a).next_back().map(|x| x.1.clone()).unwrap_or_default();
    for a in img.code.0..img.code.1 - 5 {
        let b = img.at(a);
        let v = u32::from_le_bytes(b[1..5].try_into().unwrap());
        if (b[0] == 0xE8 || b[0] == 0xE9) && a.wrapping_add(5).wrapping_add(v) == to {
            println!("{a:08X} {} in {}", if b[0] == 0xE8 { "call" } else { "jump" }, owner(a));
        }
    }
    for i in 0..img.bytes.len() - 4 {
        if u32::from_le_bytes(img.bytes[i..i + 4].try_into().unwrap()) == to {
            let a = img.base + i as u32;
            println!("{a:08X} pointer{}", if a < img.code.1 { format!(" in {}", owner(a)) } else { String::new() });
        }
    }
}

fn map() {
    let (g2, g1) = (names("Gothic_II_Addon"), names("Gothic_I_Classic"));
    let mut by_name: HashMap<&str, Vec<u32>> = HashMap::new();
    for (a, n) in &g1 {
        by_name.entry(n).or_default().push(*a);
    }
    let mut files: Vec<_> = fs::read_dir("src").unwrap().map(|f| f.unwrap().path()).filter(|p| p.extension().is_some()).collect();
    files.sort();
    for f in files {
        let text = fs::read_to_string(&f).unwrap();
        println!("== {}", f.file_name().unwrap().to_string_lossy());
        let mut seen = Vec::new();
        for (i, _) in text.match_indices("0x00") {
            let hex: String = text[i + 2..].chars().take_while(|c| c.is_ascii_hexdigit()).collect();
            if hex.len() != 8 {
                continue;
            }
            let a = u32::from_str_radix(&hex, 16).unwrap();
            if a < 0x401000 || seen.contains(&a) {
                continue;
            }
            seen.push(a);
            match g2.get(&a) {
                None => println!("{a:08X} ???????? (no name)"),
                Some(n) => match by_name.get(n.as_str()) {
                    Some(v) if v.len() == 1 => println!("{a:08X} {:08X} {n}", v[0]),
                    Some(v) => println!("{a:08X} {:08X?} {n}", v),
                    None => println!("{a:08X} -------- {n}"),
                },
            }
        }
    }
}

fn main() {
    let a: Vec<String> = env::args().skip(1).collect();
    let s: Vec<&str> = a.iter().map(|x| x.as_str()).collect();
    match s.as_slice() {
        ["map"] => map(),
        ["fields", ..] => s[1..].iter().for_each(|c| fields::fields(c)),
        ["rank", g, build, ..] => rank::rank(&names(if *g == "g1" { "Gothic_I_Classic" } else { "Gothic_II_Addon" }), build, &s[3..]),
        ["same", a, b] => same::same(a, b),
        ["dis", g, at] => dis(g, parse(at), 0),
        ["dis", g, at, n] => dis(g, parse(at), n.parse().unwrap()),
        ["find", g, t] => {
            for (k, v) in names(if *g == "g1" { "Gothic_I_Classic" } else { "Gothic_II_Addon" }) {
                if v.to_lowercase().contains(&t.to_lowercase()) {
                    println!("{k:08X} {v}");
                }
            }
        }
        ["slots", g, t, a, b] => slots(g, parse(t), parse(a), parse(b)),
        ["refs", g, at] => refs(g, parse(at)),
        _ => println!("engine map | dis g1|g2 ADDR [N] | find g1|g2 TEXT | refs g1|g2 ADDR"),
    }
}

// where a function stands in a table of virtual functions
fn slots(which: &str, table: u32, from: u32, to: u32) {
    let (img, sym) = game(which);
    for i in (from..=to).step_by(4) {
        let f = u32::from_le_bytes(img.at(table + i)[..4].try_into().unwrap());
        println!("+{i:03X} {f:08X} {}", sym.get(&f).map(|s| s.as_str()).unwrap_or("?"));
    }
}
