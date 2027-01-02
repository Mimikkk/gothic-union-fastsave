// Ranks a dump of the sampling profiler: which functions were running (inclusive) and which one was at the top (self).
use std::collections::{BTreeMap, HashMap, HashSet};
use std::fs;

struct Module {
    base: u32,
    size: u32,
    name: String,
}

// function names of our own DLL, from the map of the last build
fn own(build: &str) -> BTreeMap<u32, String> {
    let mut out = BTreeMap::new();
    let text = fs::read_to_string(format!("{build}/zFastSaveLoad.map")).unwrap_or_default();
    let mut base = 0x1000_0000u32;
    for l in text.lines() {
        if let Some(i) = l.find("Preferred load address is ") {
            base = u32::from_str_radix(l[i + 26..].trim(), 16).unwrap_or(base);
        }
        let w: Vec<&str> = l.split_whitespace().collect();
        if w.len() >= 4 && w[0].contains(':') && w[3] == "f" {
            if let Ok(a) = u32::from_str_radix(w[2], 16) {
                out.insert(a.wrapping_sub(base), w[1].trim_start_matches('?').split('@').next().unwrap_or("").to_string());
            }
        }
    }
    out
}

fn short(decl: &str) -> String {
    let s = ["__thiscall ", "__cdecl ", "__fastcall ", "__stdcall "]
        .iter()
        .filter_map(|c| decl.find(c).map(|i| i + c.len()))
        .max()
        .map(|i| &decl[i..])
        .unwrap_or(decl);
    s.split('(').next().unwrap_or(s).to_string()
}

pub fn rank(names: &BTreeMap<u32, String>, build: &str, dumps: &[&str]) {
    let own = own(build);
    let (mut incl, mut top): (HashMap<String, u32>, HashMap<String, u32>) = Default::default();
    let (mut total, mut wall) = (0u32, 0f64);
    for d in dumps {
        let raw = fs::read(d).unwrap();
        let text = String::from_utf8_lossy(&raw);
        let mut mods: Vec<Module> = Vec::new();
        for l in text.lines() {
            if let Some(v) = l.strip_prefix("# wall_ms ") {
                wall += v.trim().parse::<f64>().unwrap_or(0.0);
            }
            if let Some(m) = l.strip_prefix("module ") {
                let w: Vec<&str> = m.splitn(3, ' ').collect();
                mods.push(Module {
                    base: u32::from_str_radix(w[0], 16).unwrap(),
                    size: u32::from_str_radix(w[1], 16).unwrap(),
                    name: w[2].rsplit(92 as char).next().unwrap().to_string(),
                });
            }
            if l.is_empty() || l.starts_with('#') || l.starts_with("module") {
                continue;
            }
            let find = |a: u32| -> (u32, String) {
                let Some(m) = mods.iter().find(|m| a >= m.base && a - m.base < m.size) else { return (0, "?".into()) };
                if m.base == 0x400000 {
                    return names.range(..=a).next_back().map(|x| (*x.0, short(x.1))).unwrap_or((0, "?".into()));
                }
                if m.name.to_lowercase().starts_with("zfastsave") {
                    return own.range(..=a - m.base).next_back().map(|x| (x.0 + m.base, format!("* {}", x.1))).unwrap_or((0, "*".into()));
                }
                (0, m.name.clone())
            };
            let mut w = l.split(' ');
            let n: u32 = w.next().unwrap().parse().unwrap_or(0);
            total += n;
            // a return address belongs to the stack only if its call led to the function above it
            let mut stack: Vec<String> = Vec::new();
            let mut current = 0u32;
            for (i, f) in w.enumerate() {
                let (ret, to) = f.split_once('>').unwrap_or((f, ""));
                let (start, name) = find(u32::from_str_radix(ret, 16).unwrap_or(0));
                if i > 0 && !to.is_empty() && current != 0 && !name.starts_with('*') {
                    let (t, tname) = find(u32::from_str_radix(to, 16).unwrap_or(0));
                    if t != current && t != 0 && !tname.starts_with('*') {
                        continue;
                    }
                }
                current = start;
                stack.push(name);
            }
            let first = stack.iter().find(|s| !s.contains(".dll") && !s.contains(".DLL")).cloned().unwrap_or_default();
            *top.entry(format!("{}  <-  {}", stack[0], first)).or_default() += n;
            for s in stack.into_iter().collect::<HashSet<_>>() {
                *incl.entry(s).or_default() += n;
            }
        }
    }
    let ms = wall / dumps.len() as f64 / total.max(1) as f64;
    println!("{total} samples, {:.0} ms", wall / dumps.len() as f64);
    for (title, map, k) in [("inclusive", incl, 75), ("self", top, 40)] {
        println!("--- {title}");
        let mut v: Vec<_> = map.into_iter().collect();
        v.sort_by(|a, b| b.1.cmp(&a.1));
        for (n, c) in v.into_iter().take(k) {
            println!("{:7.1} ms  {n}", c as f64 * ms);
        }
    }
}
