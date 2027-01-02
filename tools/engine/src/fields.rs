// The fields of a class in both engines, side by side. Offsets are the comments of gothic-api.
use std::fs;

fn read(api: &str, class: &str) -> Vec<(u32, String, String)> {
    let mut out = Vec::new();
    for f in fs::read_dir(format!("deps/gothic-api/ZenGin/{api}/API")).unwrap() {
        let p = f.unwrap().path();
        let text = String::from_utf8_lossy(&fs::read(&p).unwrap()).to_string();
        let mut lines = text.lines();
        while let Some(l) = lines.next() {
            let head = l.trim_start();
            let is = ["class ", "struct "].iter().any(|k| {
                head.strip_prefix(k)
                    .map(|r| r.split(|c: char| !c.is_alphanumeric() && c != '_').next() == Some(class) && l.trim_end().ends_with('{'))
                    .unwrap_or(false)
            });
            if !is {
                continue;
            }
            let indent = l.len() - head.len();
            for l in lines.by_ref() {
                let t = l.trim_start();
                if l.len() - t.len() == indent && t.starts_with("};") {
                    break;
                }
                let Some(i) = l.find("offset ") else { continue };
                if l.len() - t.len() > indent + 2 + 4 {
                    continue;
                }
                let hex: String = l[i + 7..].chars().take_while(|c| c.is_ascii_hexdigit()).collect();
                let decl = l[..l.find(';').unwrap_or(i)].trim().to_string();
                // bit fields
                let mut words = decl.split(|c: char| c == ':' || c == '[').next().unwrap_or("").trim().rsplitn(2, ' ');
                let name = words.next().unwrap_or("").to_string();
                out.push((u32::from_str_radix(&hex, 16).unwrap_or(0), name, decl));
            }
            if !out.is_empty() {
                return out;
            }
        }
    }
    out
}

pub fn fields(class: &str) {
    let (g2, g1) = (read("Gothic_II_Addon", class), read("Gothic_I_Classic", class));
    println!("== {class}");
    for (a, n, d) in &g2 {
        match g1.iter().find(|x| x.1 == *n) {
            Some(x) => println!("  +{a:03X} +{:03X}{} {d}", x.0, if x.0 == *a { "   " } else { " **" }),
            None => println!("  +{a:03X} ----    {d}"),
        }
    }
    for (a, n, d) in &g1 {
        if !g2.iter().any(|x| x.1 == *n) {
            println!("  ---- +{a:03X}    {d}");
        }
    }
}
