const PG_EXAMPLES = {
  hello: `shuru {\n  dikha("Namaste N.A.A.G.!")\n} khatam\n`,
  variables: `shuru {\n  naam: text = "N.A.A.G."\n  version: number = 1.0\n  dikha(naam + " v" + text(version))\n} khatam\n`,
  conditions: `shuru {\n  marks = 88\n  agar marks >= 80 {\n    dikha("Grade A")\n  } nahi_to marks >= 60 {\n    dikha("Grade B")\n  } warna {\n    dikha("Keep Practicing")\n  }\n} khatam\n`,
  loops: `shuru {\n  nums = [10, 20, 30]\n  total = 0\n  har_ek n in nums {\n    total = total + n\n  }\n  dikha("Sum = " + text(total))\n} khatam\n`,
  functions: `kaam sq(n: number) -> number {\n  wapas n * n\n}\nshuru {\n  dikha("sq(9) = " + text(sq(9)))\n} khatam\n`,
  exceptions: `shuru {\n  try {\n    x = 10 / 0\n  } pakdo e {\n    dikha("Caught safely: " + text(e))\n  }\n} khatam\n`,
  json: `shuru {\n  lao "json_box"\n  data = {"lang": "N.A.A.G.", "typed": sahi}\n  s = json_likho(data)\n  dikha(s)\n} khatam\n`,
  concurrency: `kaam worker(n) {\n  wapas n * 10\n}\nshuru {\n  lao "task_box"\n  t = task_spawn("worker", [7])\n  dikha("Task result = " + text(task_wait(t)))\n} khatam\n`
};

document.addEventListener("DOMContentLoaded", () => {
  const sel = document.getElementById("pg-example");
  const editor = document.getElementById("pg-editor");
  const out = document.getElementById("pg-output");
  const btnRun = document.getElementById("pg-run");
  const btnCompile = document.getElementById("pg-compile");
  const btnReset = document.getElementById("pg-reset");

  if (!sel || !editor || !out) return;

  const loadSelected = () => {
    editor.value = PG_EXAMPLES[sel.value] || PG_EXAMPLES.hello;
  };
  loadSelected();

  sel.addEventListener("change", loadSelected);
  btnReset.addEventListener("click", () => {
    loadSelected();
    out.textContent = "Ready.";
  });

  async function callPlayground(endpoint) {
    out.textContent = "Running in isolated sandbox...";
    try {
      const res = await fetch(endpoint, {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ code: editor.value })
      });
      const data = await res.json();
      if (data.ok) {
        out.textContent = data.stdout || "(no output)";
      } else {
        out.textContent = "Error:\n" + (data.stderr || data.error || "Unknown error");
      }
    } catch (_err) {
      out.textContent =
        "Playground sandbox server not detected.\nStart locally with:\n  python playground/sandbox_server.py\nand open http://127.0.0.1:8090/";
    }
  }

  btnRun.addEventListener("click", () => callPlayground("/api/playground/run"));
  btnCompile.addEventListener("click", () => callPlayground("/api/playground/compile"));
});
