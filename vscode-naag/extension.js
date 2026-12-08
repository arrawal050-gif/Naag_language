const vscode = require('vscode');
const cp = require('child_process');
const path = require('path');
const fs = require('fs');

const KEYWORDS = [
  'shuru', 'khatam', 'agar', 'nahi_to', 'warna', 'jab_tak',
  'har_ek', 'in', 'bas_kar', 'agla', 'kaam', 'wapas', 'try', 'pakdo',
  'sahi', 'galat', 'khali', 'and', 'or', 'not'
];
const BUILTINS = [
  'dikha', 'puch', 'lao', 'number', 'text', 'lambai', 'jodo',
  'random_num', 'bar_bar', 'ruko', 'saaf_karo', 'sort_karo'
];
const MODULES = [
  'math_box', 'file_box', 'table', 'web', 'game', 'ml_box',
  'ai_box', 'json_box', 'system', 'text_box', 'awaz', 'hardware'
];
const STDLIB_FUNCS = [
  'total', 'average', 'sabse_bada', 'sabse_chhota', 'power', 'root',
  'file_padho', 'file_likho', 'file_jodo', 'script_path',
  'csv_kholo', 'rows_gino', 'filter_bada', 'table_dikhao', 'csv_save',
  'page_banao', 'heading', 'para', 'button', 'site_chalao', 'http_get', 'http_post',
  'json_padho', 'json_likho', 'tukde', 'jod_do', 'badlo', 'dhundo', 'saaf_text'
];

function getNvmExe() {
  const cfg = vscode.workspace.getConfiguration('naag');
  return cfg.get('nvmPath') || 'nvm';
}

function runCheck(doc, collection) {
  if (!doc || doc.languageId !== 'naag' || doc.isUntitled) return;
  const nvm = getNvmExe();
  cp.execFile(nvm, ['check', doc.fileName], { cwd: path.dirname(doc.fileName) }, (err, stdout, stderr) => {
    collection.delete(doc.uri);
    if (!err) return;
    const msg = (stderr || stdout || err.message || '').trim();
    const m = msg.match(/Line\s+(\d+)(?:,\s*Col\s+(\d+))?:\s*(.*)/i);
    const line = m ? Math.max(0, parseInt(m[1], 10) - 1) : 0;
    const col = (m && m[2]) ? Math.max(0, parseInt(m[2], 10) - 1) : 0;
    const text = (m && m[3]) ? m[3] : msg;
    const range = new vscode.Range(line, col, line, col + 20);
    collection.set(doc.uri, [new vscode.Diagnostic(range, text, vscode.DiagnosticSeverity.Error)]);
  });
}

function activate(context) {
  const diags = vscode.languages.createDiagnosticCollection('naag');
  context.subscriptions.push(diags);

  if (vscode.window.activeTextEditor) {
    runCheck(vscode.window.activeTextEditor.document, diags);
  }
  context.subscriptions.push(
    vscode.workspace.onDidSaveTextDocument((doc) => runCheck(doc, diags)),
    vscode.workspace.onDidOpenTextDocument((doc) => runCheck(doc, diags))
  );

  context.subscriptions.push(
    vscode.languages.registerCompletionItemProvider('naag', {
      provideCompletionItems(document) {
        const items = [];
        for (const k of KEYWORDS) items.push(new vscode.CompletionItem(k, vscode.CompletionItemKind.Keyword));
        for (const b of BUILTINS) items.push(new vscode.CompletionItem(b, vscode.CompletionItemKind.Function));
        for (const m of MODULES) items.push(new vscode.CompletionItem(m, vscode.CompletionItemKind.Module));
        for (const f of STDLIB_FUNCS) items.push(new vscode.CompletionItem(f, vscode.CompletionItemKind.Method));
        const text = document.getText();
        const fnRe = /\bkaam\s+([a-zA-Z_][a-zA-Z0-9_]*)/g;
        let match;
        while ((match = fnRe.exec(text)) !== null) {
          items.push(new vscode.CompletionItem(match[1], vscode.CompletionItemKind.Function));
        }
        return items;
      }
    })
  );

  const runInTerminal = (cmd) => {
    const term = vscode.window.activeTerminal || vscode.window.createTerminal('N.A.A.G.');
    term.show();
    term.sendText(cmd);
  };

  context.subscriptions.push(
    vscode.commands.registerCommand('naag.runFile', () => {
      const ed = vscode.window.activeTextEditor;
      if (!ed) return;
      ed.document.save().then(() => runInTerminal(`${getNvmExe()} "${ed.document.fileName}"`));
    }),
    vscode.commands.registerCommand('naag.buildProject', () => {
      const ws = vscode.workspace.workspaceFolders && vscode.workspace.workspaceFolders[0];
      if (ws && fs.existsSync(path.join(ws.uri.fsPath, 'naag.json'))) {
        runInTerminal(`${getNvmExe()} build`);
      } else if (vscode.window.activeTextEditor) {
        runInTerminal(`${getNvmExe()} compile "${vscode.window.activeTextEditor.document.fileName}"`);
      }
    }),
    vscode.commands.registerCommand('naag.checkFile', () => {
      const ed = vscode.window.activeTextEditor;
      if (!ed) return;
      ed.document.save().then(() => runCheck(ed.document, diags));
    })
  );
}

function deactivate() {}

module.exports = { activate, deactivate };
