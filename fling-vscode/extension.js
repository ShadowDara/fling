const path = require("path");
const fs = require("fs");
const vscode = require("vscode");
const { LanguageClient, TransportKind } = require("vscode-languageclient/node");

let client;

function resolveServerPath(context) {
  // 1. Explizit konfigurierter Pfad
  const configured = vscode.workspace.getConfiguration("fling").get("serverPath");
  if (configured && configured.trim() !== "") return configured.trim();

  // 2. Mitgeliefertes Binary im Extension-Ordner (server/fling-lsp[.exe])
  const exe = process.platform === "win32" ? "fling-lsp.exe" : "fling-lsp";
  const bundled = path.join(context.extensionPath, "server", exe);
  if (fs.existsSync(bundled)) return bundled;

  // 3. Fallback: im PATH suchen
  return "fling-lsp";
}

async function startClient(context) {
  const command = resolveServerPath(context);

  const serverOptions = {
    command,
    args: [],
    transport: TransportKind.stdio,
  };

  const clientOptions = {
    documentSelector: [
      { scheme: "file", language: "fling" },
      { scheme: "untitled", language: "fling" },
    ],
    synchronize: {
      // Der Server löst import("datei.fling") auf; ändert sich eine
      // .fling-Datei auf der Platte, analysiert er offene Dokumente neu.
      fileEvents: vscode.workspace.createFileSystemWatcher("**/*.fling"),
    },
  };

  client = new LanguageClient("fling-lsp", "Fling Language Server", serverOptions, clientOptions);

  try {
    await client.start();
  } catch (err) {
    client = undefined;
    vscode.window.showErrorMessage(
      `Fling LSP konnte nicht gestartet werden (${command}): ${err.message}. ` +
        `Setze "fling.serverPath" in den Einstellungen auf den Pfad zu fling-lsp(.exe).`
    );
  }
}

async function stopClient() {
  const c = client;
  client = undefined;
  if (c) {
    try {
      await c.stop();
    } catch (_) {
      // Server war schon beendet
    }
  }
}

async function restartClient(context) {
  await stopClient();
  await startClient(context);
}

function activate(context) {
  startClient(context);

  context.subscriptions.push(
    vscode.commands.registerCommand("fling.restartServer", async () => {
      await restartClient(context);
      vscode.window.showInformationMessage("Fling Language Server neu gestartet.");
    }),
    vscode.workspace.onDidChangeConfiguration((e) => {
      if (e.affectsConfiguration("fling.serverPath")) {
        restartClient(context);
      }
    })
  );
}

function deactivate() {
  return stopClient();
}

module.exports = { activate, deactivate };
