const path = require("path");
const fs = require("fs");
const vscode = require("vscode");
const { LanguageClient, TransportKind } = require("vscode-languageclient/node");

let client;

function resolveServerPath(context) {
  // 1. Explizit konfigurierter Pfad
  const configured = vscode.workspace.getConfiguration("fling").get("serverPath");
  if (configured && configured.trim() !== "") return configured;

  // 2. Mitgeliefertes Binary im Extension-Ordner (server/fling-lsp[.exe])
  const exe = process.platform === "win32" ? "fling-lsp.exe" : "fling-lsp";
  const bundled = path.join(context.extensionPath, "server", exe);
  if (fs.existsSync(bundled)) return bundled;

  // 3. Fallback: im PATH suchen
  return "fling-lsp";
}

function activate(context) {
  const command = resolveServerPath(context);

  const serverOptions = {
    command,
    args: [],
    transport: TransportKind.stdio,
  };

  const clientOptions = {
    documentSelector: [{ scheme: "file", language: "fling" }],
  };

  client = new LanguageClient("fling-lsp", "Fling Language Server", serverOptions, clientOptions);

  client.start().catch((err) => {
    vscode.window.showErrorMessage(
      `Fling LSP konnte nicht gestartet werden (${command}): ${err.message}. ` +
        `Setze "fling.serverPath" in den Einstellungen auf den Pfad zu fling-lsp.exe.`
    );
  });

  context.subscriptions.push({ dispose: () => client && client.stop() });
}

function deactivate() {
  return client ? client.stop() : undefined;
}

module.exports = { activate, deactivate };
