// Two saves of Gothic I with the same content? Compares every value of the archives, with its name and the object it belongs to.
use std::collections::HashMap;
use std::fs;

struct Value {
    path: String,
    data: Vec<u8>,
}

fn u16_at(v: &[u8], i: usize) -> usize {
    u16::from_le_bytes(v[i..i + 2].try_into().unwrap()) as usize
}
fn u32_at(v: &[u8], i: usize) -> usize {
    u32::from_le_bytes(v[i..i + 4].try_into().unwrap()) as usize
}

fn read(v: &[u8]) -> Option<Vec<Value>> {
    let mut p = v.windows(5).position(|w| w == b"\nEND\n")? + 5;
    if u32_at(v, p) != 2 {
        return None;
    }
    let table = u32_at(v, p + 8);
    p += 12;
    let mut names: HashMap<usize, String> = HashMap::new();
    let mut t = table + 4;
    for _ in 0..u32_at(v, table) {
        let n = u16_at(v, t);
        names.insert(u16_at(v, t + 2), String::from_utf8_lossy(&v[t + 8..t + 8 + n]).to_string());
        t += 8 + n;
    }
    let (mut out, mut open, mut name) = (Vec::new(), Vec::<String>::new(), String::new());
    while p < table {
        let kind = v[p];
        p += 1;
        let n = match kind {
            1 | 9 | 0x10 => {
                p += 2;
                u16_at(v, p - 2)
            }
            4 => 1,
            5 => 2,
            7 => 12,
            _ => 4,
        };
        let data = v[p..p + n].to_vec();
        p += n;
        if kind == 0x12 {
            name = names.get(&u32_at(&data, 0)).cloned().unwrap_or("?".into());
            continue;
        }
        if kind == 1 && data.first() == Some(&b'[') && data.last() == Some(&b']') {
            if data.len() == 2 {
                open.pop();
            } else {
                // class of the object, without its number
                let s = String::from_utf8_lossy(&data).to_string();
                open.push(s.rsplit_once(' ').map(|x| x.0.to_string()).unwrap_or(s));
            }
        }
        out.push(Value { path: format!("{} / {name} ({kind:X})", open.last().cloned().unwrap_or_default()), data });
    }
    Some(out)
}

pub fn same(a: &str, b: &str) {
    for n in ["LOG.SAV", "SAVEDAT.SAV", "SAVEINFO.SAV", "WORLD.SAV", "FREEMINE.SAV"] {
        let (Ok(x), Ok(y)) = (fs::read(format!("{a}/{n}")), fs::read(format!("{b}/{n}"))) else { continue };
        let (Some(p), Some(q)) = (read(&x), read(&y)) else {
            println!("{n}: {}", if x == y { "the same" } else { "not an archive that is known, different" });
            continue;
        };
        let mut diff: HashMap<&str, (usize, String)> = HashMap::new();
        // raw data: which bits differ, in which byte
        let mut bits: HashMap<(&str, usize), (usize, u8)> = HashMap::new();
        for (x, y) in p.iter().zip(&q) {
            if x.path == y.path && x.data == y.data {
                continue;
            }
            if x.path == y.path && x.path.ends_with("(9)") && !x.path.contains("oCNpc") && x.data.len() == y.data.len() {
                for i in 0..x.data.len() {
                    if x.data[i] != y.data[i] {
                        let b = bits.entry((&x.path, i)).or_default();
                        b.0 += 1;
                        b.1 |= x.data[i] ^ y.data[i];
                    }
                }
            }
            let e = diff.entry(&x.path).or_insert_with(|| {
                (
                    0,
                    format!(
                        "{:02X?} / {:02X?} {}",
                        &x.data[..x.data.len().min(90)],
                        &y.data[..y.data.len().min(90)],
                        if x.path == y.path { "" } else { &y.path }
                    ),
                )
            });
            e.0 += 1;
        }
        println!("{n}: {} and {} values, {} different", p.len(), q.len(), diff.values().map(|d| d.0).sum::<usize>());
        let mut b: Vec<_> = bits.into_iter().collect();
        b.sort();
        for ((path, i), (c, mask)) in b {
            println!("   {c:6}  {path} byte {i}, bits {mask:08b}");
        }
        let mut d: Vec<_> = diff.into_iter().collect();
        d.sort_by_key(|x| std::cmp::Reverse(x.1 .0));
        for (path, (c, example)) in d.into_iter().take(12) {
            println!("   {c:6}  {path}\n           {}", &example[..example.len().min(420)]);
        }
    }
}
