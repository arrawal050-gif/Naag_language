# N.A.A.G. Developer Tutorials

## 1. Beginner: Hello World & Control Flow (Roman Hinglish)
```naag
shuru
  maan_lo naam = "Anuj"
  dikhao "Namaste " + naam

  maan_lo umar = 20
  agar umar >= 18 toh
    dikhao "Aap vote kar sakte ho"
  warna
    dikhao "Aap abhi chhote ho"
  khatam
khatam
```

## 2. Optional Static Typing (`nvm check`)
```naag
kaam add_nums(a: number, b: number) -> number {
  wapas a + b
}
shuru {
  res: number = add_nums(10, 20)
  dikha(res)
} khatam
```

## 3. Package Development & Publishing
1. Initialize a package: `nvm pkg init my_utils`
2. Edit `naag-package.json` (`name`, `version`, `entry`) and `src/main.ng`.
3. Authenticate and publish to a registry:
   ```bash
   nvm pkg login --user <user> --password <pass>
   nvm pkg publish
   ```

## 4. Native C ABI FFI (`ffi_box`)
```naag
shuru {
  lao "ffi_box"
  h = ffi_open("./my_lib.dll")
  fn = ffi_bind(h, "add_i32", "i32:i32,i32")
  dikha(ffi_call(fn, [19, 23]))
  ffi_close(h)
} khatam
```
Set `NAAG_FFI_ALLOWED_DIR` in production to restrict native library loading to a canonicalized directory.

## 5. Isolated Worker-VM Concurrency (`task_box`)
```naag
kaam square(n) {
  wapas n * n
}
shuru {
  lao "task_box"
  t = task_spawn("square", [12])
  dikha(task_wait(t))
} khatam
```

## 6. Naag Studio IDE
Launch `bin/naag_idle.exe` (or via Start Menu after installer setup). Press **F5** to execute the active `.ng` file in the integrated terminal.
