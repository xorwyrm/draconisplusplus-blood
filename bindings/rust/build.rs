use std::{
  env,
  path::{Path, PathBuf},
};

fn main() {
  let manifest_dir = env::var("CARGO_MANIFEST_DIR").unwrap();
  let out_dir = env::var("OUT_DIR").unwrap();

  let repo_root = Path::new(&manifest_dir)
    .parent()
    .and_then(|p| p.parent())
    .expect("Failed to find repository root");

  let include_dir = env::var_os("DRACONIS_INCLUDE_DIR")
    .map(PathBuf::from)
    .unwrap_or_else(|| repo_root.join("c-api/include"));
  let lib_dir = env::var_os("DRACONIS_LIB_DIR")
    .map(PathBuf::from)
    .unwrap_or_else(|| repo_root.join("out/lib"));

  println!("cargo:rerun-if-env-changed=DRACONIS_INCLUDE_DIR");
  println!("cargo:rerun-if-env-changed=DRACONIS_LIB_DIR");
  println!(
    "cargo:rerun-if-changed={}",
    include_dir.join("draconis_c.h").display()
  );

  generate_bindings(&include_dir, &out_dir);
  link_library(&lib_dir);
}

fn generate_bindings(include_dir: &Path, out_dir: &str) {
  let header_path = include_dir.join("draconis_c.h");

  let builder = bindgen::Builder::default()
    .header(header_path.to_string_lossy())
    .parse_callbacks(Box::new(bindgen::CargoCallbacks::new()))
    .generate_block(true)
    .block_extern_crate(true)
    .default_enum_style(bindgen::EnumVariation::Consts)
    .allowlist_function("Drac.*")
    .allowlist_type("Drac.*");

  let bindings = builder.generate().expect("Unable to generate bindings");

  bindings
    .write_to_file(PathBuf::from(out_dir).join("bindings.rs"))
    .expect("Couldn't write bindings!");
}

fn link_library(lib_dir: &Path) {
  println!("cargo:rustc-link-search=native={}", lib_dir.display());
  println!("cargo:rustc-link-lib=dylib=draconis_c");
}
