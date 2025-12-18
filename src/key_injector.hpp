#pragma once

/*
 Injeção de teclas via WinAPI (SendInput)
 - Suporta combos como "ctrl+q", "shift+2" e teclas simples ("a", "1").
 - Mapeia string -> modificadores + VK principal.
*/

#include <QString>
#include <optional>
#include <windows.h>

struct HotkeyCombo {
  UINT mods{0};   // MOD_CONTROL, MOD_SHIFT, MOD_ALT (para registro); aqui usamos para ordem de Press/Release
  UINT vk{0};     // VK_* principal
};

// Converte strings estilo Python ("ctrl+q", "shift+2") para combo WinAPI.
std::optional<HotkeyCombo> parseHotkey(const QString& str);

// Pressiona e solta a combinação. Ignora silenciosamente se inválida.
void pressAndRelease(const QString& str);
