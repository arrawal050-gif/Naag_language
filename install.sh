#!/usr/bin/env bash
set -e

REPO_RELEASE_BASE="https://github.com/arrawal050-gif/Naag_language/releases/download/v1.0.0"
OS="$(uname -s)"

echo "Installing Naag Programming Language (NVM v1.0.0)..."

case "$OS" in
  Linux)
    TMP_DEB="/tmp/naag-nvm-1.0.0-linux-amd64.deb"
    curl -fsSL "$REPO_RELEASE_BASE/naag-nvm-1.0.0-linux-amd64.deb" -o "$TMP_DEB"
    if command -v apt-get >/dev/null 2>&1; then
      sudo apt-get install -y "$TMP_DEB"
    else
      sudo dpkg -i "$TMP_DEB"
    fi
    rm -f "$TMP_DEB"
    ;;
  Darwin)
    TMP_PKG="/tmp/Naag-1.0.0-macos.pkg"
    curl -fsSL "$REPO_RELEASE_BASE/Naag-1.0.0-macos.pkg" -o "$TMP_PKG"
    sudo installer -pkg "$TMP_PKG" -target /
    rm -f "$TMP_PKG"
    ;;
  *)
    echo "Unsupported OS: $OS"
    exit 1
    ;;
esac

if [ -d "$HOME/.vscode" ] && [ -d "/usr/local/share/naag/vscode-naag" ]; then
  mkdir -p "$HOME/.vscode/extensions"
  rm -rf "$HOME/.vscode/extensions/naag-language-1.0.0"
  cp -R "/usr/local/share/naag/vscode-naag" "$HOME/.vscode/extensions/naag-language-1.0.0"
fi

printf "\033[0;32mNaag v1.0.0 installed! Run: nvm --version\033[0m\n"
