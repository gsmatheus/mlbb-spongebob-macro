# -*- coding: utf-8 -*-
"""
Macro por Grupos (Bluestacks-friendly)

Principais melhorias vs. versão anterior:
- Correções de thread-safety (toda atualização de UI ocorre no thread Qt via Signals).
- Backpressure na fila (evita crescimento infinito e travamentos quando loops/atalhos disparam em excesso).
- Estruturação e nomes mais claros (Clean Code).
- Encerramento mais robusto (remove hotkeys, desliga executor, tenta unhook do mouse).

Requisitos:
    pip install PySide6 keyboard mouse
"""

from __future__ import annotations

import json
import os
import queue
import subprocess
import sys
import threading
import time
from dataclasses import dataclass, asdict
from typing import Any, Dict, List, Optional

# ----------------------------------------------------------------------
# Auto-instalação de dependências (mantida por compatibilidade)
# ----------------------------------------------------------------------
def ensure_package(pkg_name: str, import_name: Optional[str] = None) -> None:
    """
    Garante que o pacote esteja instalado. Se não estiver, instala via pip.
    Observação: instalar dependências em tempo de execução pode demorar;
    por isso mantemos, mas com mensagens claras.
    """
    import_name = import_name or pkg_name
    try:
        __import__(import_name)
        return
    except ImportError:
        print(f"[INFO] Pacote '{pkg_name}' não encontrado. Instalando...")

    try:
        subprocess.check_call([sys.executable, "-m", "pip", "install", pkg_name])
        print(f"[INFO] Pacote '{pkg_name}' instalado com sucesso.")
    except Exception as exc:
        print(f"[ERRO] Falha ao instalar '{pkg_name}': {exc}")
        raise

    __import__(import_name)


ensure_package("PySide6", "PySide6")
ensure_package("keyboard", "keyboard")
ensure_package("mouse", "mouse")

from PySide6.QtCore import Qt, Signal, Slot
from PySide6.QtGui import QPalette, QColor
from PySide6.QtWidgets import (
    QApplication,
    QCheckBox,
    QDoubleSpinBox,
    QGroupBox,
    QHBoxLayout,
    QLabel,
    QLineEdit,
    QListWidget,
    QListWidgetItem,
    QMessageBox,
    QPushButton,
    QRadioButton,
    QSpinBox,
    QVBoxLayout,
    QWidget,
)

import keyboard  # type: ignore
import mouse  # type: ignore

CONFIG_FILE = "macro_config.json"


# ----------------------------------------------------------------------
# Modelos de dados
# ----------------------------------------------------------------------
@dataclass
class KeyAction:
    key: str
    repeats: int = 1


@dataclass
class MacroGroup:
    name: str = "Grupo"
    hotkey: str = ""
    use_global_delay: bool = True
    delay: float = 1.0
    keys: List[KeyAction] = None  # type: ignore
    selected: bool = False
    loop_enabled: bool = False

    # Estado interno (não serializa)
    loop_running: bool = False

    def __post_init__(self) -> None:
        if self.keys is None:
            self.keys = []


def group_from_dict(data: Dict[str, Any]) -> MacroGroup:
    keys_raw = data.get("keys", []) or []
    keys: List[KeyAction] = []
    for item in keys_raw:
        try:
            keys.append(KeyAction(key=str(item.get("key", "")).strip(), repeats=int(item.get("repeats", 1))))
        except Exception:
            # Se houver lixo no JSON, ignora item
            continue

    g = MacroGroup(
        name=str(data.get("name", "Grupo")),
        hotkey=str(data.get("hotkey", "")).strip(),
        use_global_delay=bool(data.get("use_global_delay", True)),
        delay=float(data.get("delay", 1.0)),
        keys=keys,
        selected=bool(data.get("selected", False)),
        loop_enabled=bool(data.get("loop_enabled", False)),
    )
    g.loop_running = False
    return g


def group_to_dict(g: MacroGroup) -> Dict[str, Any]:
    # Remove estado interno e mantém formato compatível com o JSON antigo
    return {
        "name": g.name,
        "hotkey": g.hotkey,
        "use_global_delay": g.use_global_delay,
        "delay": float(g.delay),
        "keys": [asdict(k) for k in g.keys],
        "selected": bool(g.selected),
        "loop_enabled": bool(g.loop_enabled),
    }


# ----------------------------------------------------------------------
# App
# ----------------------------------------------------------------------
class MacroApp(QWidget):
    """
    UI + Orquestração das macros.

    Observação importante:
    - As bibliotecas `keyboard` e `mouse` usam threads próprios/hook global.
      Para evitar travamentos, NUNCA atualizamos UI diretamente desses threads.
      Usamos Signals para "voltar" pro thread da GUI.
    """

    # Signals para thread-safety
    sig_group_hotkey_captured = Signal(str)
    sig_multi_hotkey_captured = Signal(str)
    sig_item_key_captured = Signal(str, str)  # hotkey, original_placeholder
    sig_toggle_macros_requested = Signal()
    sig_set_status_text = Signal(str, str)  # text, css

    def __init__(self) -> None:
        super().__init__()

        self.setWindowTitle("Macro por Grupos")
        self.resize(1100, 600)

        # Estado
        self.groups: List[MacroGroup] = []
        self.group_cards: List[QWidget] = []
        self.is_listening: bool = False

        self.is_capturing_group_hotkey = False
        self.is_capturing_key = False
        self.is_capturing_multi_hotkey = False

        self.hotkey_ids: List[Any] = []
        self.multi_hotkey: str = ""

        # Fila e executor (com limite para evitar travamentos por crescimento infinito)
        self.queue_maxsize = 3000
        self.task_queue: "queue.Queue[Optional[Dict[str, Any]]]" = queue.Queue(maxsize=self.queue_maxsize)
        self.executor_running = True
        self.executor_thread = threading.Thread(target=self._executor_loop, daemon=True)
        self.executor_thread.start()

        # Signals
        self.sig_group_hotkey_captured.connect(self._on_group_hotkey_captured_ui)
        self.sig_multi_hotkey_captured.connect(self._on_multi_hotkey_captured_ui)
        self.sig_item_key_captured.connect(self._on_item_key_captured_ui)
        self.sig_toggle_macros_requested.connect(self._toggle_macros_ui)
        self.sig_set_status_text.connect(self._set_status_ui)

        # UI
        self._setup_ui()
        self._apply_base_style()

        # Config
        self.load_config()
        self.refresh_group_list()

        if self.groups:
            self.group_list.setCurrentRow(0)

        # Hook global do mouse
        self._mouse_hooked = False
        try:
            mouse.hook(self._mouse_global_handler)
            self._mouse_hooked = True
        except Exception as exc:
            print(f"[ATENÇÃO] Não foi possível registrar hook global do mouse: {exc}")

    # ------------------------------------------------------------------
    # UI / Estilo
    # ------------------------------------------------------------------
    def _setup_ui(self) -> None:
        main_layout = QHBoxLayout()
        self.setLayout(main_layout)

        main_layout.addLayout(self._build_left_panel(), 3)
        main_layout.addLayout(self._build_center_panel(), 4)
        main_layout.addLayout(self._build_right_panel(), 3)

    def _apply_base_style(self) -> None:
        self.setStyleSheet(
            """
            QWidget { font-family: 'Segoe UI', Arial; font-size: 10pt; }
            QGroupBox {
                font-weight: bold;
                border: 1px solid #E0E0E0;
                border-radius: 8px;
                margin-top: 10px;
                background-color: #FFFFFF;
            }
            QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 2px 6px; }
            QPushButton {
                padding: 5px 10px;
                border-radius: 6px;
                border: 1px solid #CCCCCC;
                background-color: #FAFAFA;
            }
            QPushButton:hover { background-color: #F0F0F0; }
            QListWidget { background-color: #FAFAFA; border: 1px solid #DDDDDD; border-radius: 8px; }
            QLabel#TitleLabel { font-size: 14px; font-weight: bold; }
            """
        )

    # ----------------- Painel Esquerdo -----------------------
    def _build_left_panel(self) -> QVBoxLayout:
        layout = QVBoxLayout()

        title = QLabel("Grupos")
        title.setObjectName("TitleLabel")
        layout.addWidget(title)

        self.group_list = QListWidget()
        self.group_list.currentRowChanged.connect(self.on_group_selected)
        layout.addWidget(self.group_list)

        btn_row = QHBoxLayout()
        self.btn_add_group = QPushButton("Novo grupo")
        self.btn_remove_group = QPushButton("Remover grupo")
        self.btn_add_group.clicked.connect(self.add_group)
        self.btn_remove_group.clicked.connect(self.remove_group)
        btn_row.addWidget(self.btn_add_group)
        btn_row.addWidget(self.btn_remove_group)
        layout.addLayout(btn_row)

        hint = QLabel(
            "• Use os cards para ver o estado de cada grupo.\n"
            "• O checkbox do card controla se entra na execução simultânea."
        )
        hint.setStyleSheet("font-size: 9pt; color: #555555;")
        layout.addWidget(hint)

        return layout

    # ----------------- Painel Central -----------------------
    def _build_center_panel(self) -> QVBoxLayout:
        layout = QVBoxLayout()

        group_box = QGroupBox("Editor do grupo")
        group_layout = QVBoxLayout(group_box)

        # Nome
        name_row = QHBoxLayout()
        name_row.addWidget(QLabel("Nome do grupo:"))
        self.group_name_input = QLineEdit()
        self.group_name_input.editingFinished.connect(self.on_group_name_changed)
        name_row.addWidget(self.group_name_input)
        group_layout.addLayout(name_row)

        # Hotkey
        hotkey_row = QHBoxLayout()
        self.hotkey_label = QLabel("Hotkey: (não definida)")
        self.btn_capture_hotkey = QPushButton("Capturar hotkey")
        self.btn_clear_hotkey = QPushButton("Limpar")
        self.btn_capture_hotkey.clicked.connect(self.capture_group_hotkey)
        self.btn_clear_hotkey.clicked.connect(self.clear_group_hotkey)
        hotkey_row.addWidget(self.hotkey_label)
        hotkey_row.addWidget(self.btn_capture_hotkey)
        hotkey_row.addWidget(self.btn_clear_hotkey)
        group_layout.addLayout(hotkey_row)

        # Loop
        loop_row = QHBoxLayout()
        self.loop_checkbox = QCheckBox("Executar este grupo em loop contínuo")
        self.loop_checkbox.toggled.connect(self.on_group_loop_toggled)
        loop_row.addWidget(self.loop_checkbox)
        loop_row.addStretch()
        group_layout.addLayout(loop_row)

        # Delay
        delay_box = QGroupBox("Delay do grupo")
        delay_layout = QVBoxLayout(delay_box)

        self.delay_use_global_radio = QRadioButton("Usar delay global")
        self.delay_use_custom_radio = QRadioButton("Usar delay personalizado:")
        self.delay_use_global_radio.toggled.connect(self.on_delay_mode_changed)
        self.delay_use_custom_radio.toggled.connect(self.on_delay_mode_changed)

        custom_row = QHBoxLayout()
        self.group_delay_input = QDoubleSpinBox()
        self.group_delay_input.setRange(0.01, 10.0)
        self.group_delay_input.setDecimals(2)
        self.group_delay_input.setSingleStep(0.1)
        self.group_delay_input.setValue(1.0)
        self.group_delay_input.valueChanged.connect(self.on_group_delay_changed)
        custom_row.addWidget(self.delay_use_custom_radio)
        custom_row.addWidget(self.group_delay_input)

        delay_layout.addWidget(self.delay_use_global_radio)
        delay_layout.addLayout(custom_row)
        group_layout.addWidget(delay_box)

        # Lista de teclas
        keys_title = QLabel("Teclas do grupo (em ordem):")
        keys_title.setStyleSheet("font-weight: bold;")
        group_layout.addWidget(keys_title)

        self.keys_list = QListWidget()
        group_layout.addWidget(self.keys_list)

        # Adicionar/editar tecla
        key_box = QGroupBox("Adicionar / Editar tecla")
        key_layout = QVBoxLayout(key_box)

        key_row = QHBoxLayout()
        self.key_input = QLineEdit()
        self.key_input.setPlaceholderText("Tecla (ex: a, 1, ctrl+q, shift+2)")
        self.btn_capture_key = QPushButton("Capturar tecla")
        self.btn_capture_key.clicked.connect(self.capture_key_for_item)
        key_row.addWidget(QLabel("Tecla:"))
        key_row.addWidget(self.key_input)
        key_row.addWidget(self.btn_capture_key)

        repeats_row = QHBoxLayout()
        self.key_repeats_input = QSpinBox()
        self.key_repeats_input.setRange(1, 100)
        self.key_repeats_input.setValue(1)
        repeats_row.addWidget(QLabel("Repetições:"))
        repeats_row.addWidget(self.key_repeats_input)

        key_btn_row = QHBoxLayout()
        self.btn_add_or_update_key = QPushButton("Salvar tecla no grupo")
        self.btn_remove_key = QPushButton("Remover selecionada")
        self.btn_add_or_update_key.clicked.connect(self.add_or_update_key)
        self.btn_remove_key.clicked.connect(self.remove_selected_key)
        key_btn_row.addWidget(self.btn_add_or_update_key)
        key_btn_row.addWidget(self.btn_remove_key)

        key_layout.addLayout(key_row)
        key_layout.addLayout(repeats_row)
        key_layout.addLayout(key_btn_row)

        group_layout.addWidget(key_box)

        layout.addWidget(group_box)
        return layout

    # ----------------- Painel Direito -----------------------
    def _build_right_panel(self) -> QVBoxLayout:
        layout = QVBoxLayout()

        global_box = QGroupBox("Configurações gerais")
        global_layout = QVBoxLayout(global_box)

        # Delay global
        delay_row = QHBoxLayout()
        delay_row.addWidget(QLabel("Delay global padrão (s):"))
        self.global_delay_input = QDoubleSpinBox()
        self.global_delay_input.setRange(0.01, 10.0)
        self.global_delay_input.setDecimals(2)
        self.global_delay_input.setSingleStep(0.1)
        self.global_delay_input.setValue(1.0)
        delay_row.addWidget(self.global_delay_input)
        global_layout.addLayout(delay_row)

        # Status
        self.status_label = QLabel("🔴 Macros desativados")
        self.status_label.setAlignment(Qt.AlignCenter)
        self.status_label.setStyleSheet("color: red; font-weight: bold;")
        global_layout.addWidget(self.status_label)

        btn_state_row = QHBoxLayout()
        self.btn_activate = QPushButton("Ativar macros")
        self.btn_deactivate = QPushButton("Desativar macros")
        self.btn_activate.clicked.connect(self.activate_macros)
        self.btn_deactivate.clicked.connect(self.deactivate_macros)
        btn_state_row.addWidget(self.btn_activate)
        btn_state_row.addWidget(self.btn_deactivate)
        global_layout.addLayout(btn_state_row)

        # Execução simultânea
        multi_box = QGroupBox("Execução simultânea de grupos selecionados")
        multi_layout = QVBoxLayout(multi_box)

        multi_hotkey_row = QHBoxLayout()
        self.multi_hotkey_label = QLabel("Hotkey global: (não definida)")
        self.btn_capture_multi_hotkey = QPushButton("Capturar hotkey")
        self.btn_clear_multi_hotkey = QPushButton("Limpar")
        self.btn_capture_multi_hotkey.clicked.connect(self.capture_multi_hotkey)
        self.btn_clear_multi_hotkey.clicked.connect(self.clear_multi_hotkey)
        multi_hotkey_row.addWidget(self.multi_hotkey_label)
        multi_hotkey_row.addWidget(self.btn_capture_multi_hotkey)
        multi_hotkey_row.addWidget(self.btn_clear_multi_hotkey)

        self.btn_run_selected = QPushButton("Executar grupos selecionados agora")
        self.btn_run_selected.clicked.connect(self.run_multi_selected_groups)

        multi_layout.addLayout(multi_hotkey_row)
        multi_layout.addWidget(self.btn_run_selected)

        global_layout.addWidget(multi_box)

        # Salvar
        self.btn_save_config = QPushButton("Salvar configurações")
        self.btn_save_config.clicked.connect(self.save_config)
        global_layout.addWidget(self.btn_save_config)

        self.save_status_label = QLabel("")
        self.save_status_label.setAlignment(Qt.AlignCenter)
        global_layout.addWidget(self.save_status_label)

        info_label = QLabel(
            "Dicas:\n"
            "• Hotkeys por grupo + hotkey global.\n"
            "• Loop por grupo se quiser repetição infinita.\n"
            "• Checkbox dos cards define quem entra na execução simultânea.\n\n"
            "Pausa: segure o botão ESQUERDO do mouse.\n"
            "Toggle geral: clique com o botão DIREITO do mouse.\n"
            "Desativar macros = nova sessão (zera fila e loops)."
        )
        info_label.setWordWrap(True)
        info_label.setStyleSheet("font-size: 9pt; color: #555555;")
        global_layout.addWidget(info_label)

        global_layout.addStretch()
        layout.addWidget(global_box)
        return layout

    # ------------------------------------------------------------------
    # Helpers: grupo selecionado
    # ------------------------------------------------------------------
    def _current_group_index(self) -> int:
        return int(self.group_list.currentRow())

    def _get_group(self, index: int) -> Optional[MacroGroup]:
        if 0 <= index < len(self.groups):
            return self.groups[index]
        return None

    # ------------------------------------------------------------------
    # Grupos: criação, remoção, listagem
    # ------------------------------------------------------------------
    @Slot()
    def add_group(self) -> None:
        self.groups.append(MacroGroup(name=f"Grupo {len(self.groups) + 1}"))
        self.refresh_group_list()
        self.group_list.setCurrentRow(len(self.groups) - 1)

    @Slot()
    def remove_group(self) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return

        confirm = QMessageBox.question(
            self,
            "Remover grupo",
            f"Tem certeza que deseja remover o grupo '{group.name}'?",
            QMessageBox.Yes | QMessageBox.No,
        )
        if confirm == QMessageBox.No:
            return

        self.groups.pop(index)
        self.refresh_group_list()

        if self.is_listening:
            self.register_all_hotkeys()

    def refresh_group_list(self) -> None:
        self.group_list.blockSignals(True)
        self.group_list.clear()
        self.group_cards.clear()

        for idx, group in enumerate(self.groups):
            item = QListWidgetItem()
            card_container = self._create_group_card(idx, group)
            item.setSizeHint(card_container.sizeHint())
            self.group_list.addItem(item)
            self.group_list.setItemWidget(item, card_container)
            self.group_cards.append(card_container)

        self.group_list.blockSignals(False)

    def _create_group_card(self, index: int, group: MacroGroup) -> QWidget:
        container = QWidget()
        container_layout = QVBoxLayout(container)
        container_layout.setContentsMargins(0, 0, 0, 0)

        card = QWidget()
        card_layout = QVBoxLayout(card)
        card_layout.setContentsMargins(10, 6, 10, 6)

        top_row = QHBoxLayout()
        select_cb = QCheckBox("Selecionar para execução simultânea")
        select_cb.setChecked(group.selected)
        select_cb.toggled.connect(lambda checked, idx=index: self.on_group_select_toggled(idx, checked))
        top_row.addWidget(select_cb)
        top_row.addStretch()
        card_layout.addLayout(top_row)

        middle_row = QHBoxLayout()
        name_label = QLabel(group.name or "Grupo")
        name_label.setStyleSheet("font-weight: bold;")

        hotkey_text = f"Hotkey: {group.hotkey}" if group.hotkey else "Hotkey: -"
        loop_text = "Loop: ON" if group.loop_enabled else "Loop: OFF"

        hotkey_label = QLabel(hotkey_text)
        loop_label = QLabel(loop_text)
        loop_label.setStyleSheet("color: #555555;")

        middle_row.addWidget(name_label)
        middle_row.addStretch()
        middle_row.addWidget(hotkey_label)
        middle_row.addWidget(loop_label)
        card_layout.addLayout(middle_row)

        self._apply_card_background(card, selected=group.selected)

        divider = QWidget()
        divider.setFixedHeight(1)
        divider.setStyleSheet("background-color: #E0E0E0; margin-left: 8px; margin-right: 8px;")

        container_layout.addWidget(card)
        container_layout.addWidget(divider)

        # refs
        card._select_cb = select_cb
        card._name_label = name_label
        card._hotkey_label = hotkey_label
        card._loop_label = loop_label

        return container

    def _apply_card_background(self, card: QWidget, selected: bool) -> None:
        if selected:
            card.setStyleSheet("background-color: #E8F5E9; border-radius: 6px;")
        else:
            card.setStyleSheet("background-color: #FFFFFF; border-radius: 6px;")

    def _update_group_card_visual(self, index: int) -> None:
        group = self._get_group(index)
        if group is None or index >= len(self.group_cards):
            return

        card_container = self.group_cards[index]
        card = card_container.layout().itemAt(0).widget()

        card._select_cb.blockSignals(True)
        card._select_cb.setChecked(group.selected)
        card._select_cb.blockSignals(False)

        card._name_label.setText(group.name or "Grupo")
        card._hotkey_label.setText(f"Hotkey: {group.hotkey}" if group.hotkey else "Hotkey: -")
        card._loop_label.setText("Loop: ON" if group.loop_enabled else "Loop: OFF")

        self._apply_card_background(card, selected=group.selected)

    @Slot()
    def on_group_select_toggled(self, index: int, checked: bool) -> None:
        group = self._get_group(index)
        if group is None:
            return
        group.selected = bool(checked)
        self._update_group_card_visual(index)

    @Slot()
    def on_group_selected(self, index: int) -> None:
        group = self._get_group(index)
        if group is None:
            self.clear_group_editor()
            return
        self.load_group_into_editor(group)

    # ------------------------------------------------------------------
    # Editor do grupo
    # ------------------------------------------------------------------
    def clear_group_editor(self) -> None:
        self.group_name_input.clear()
        self.hotkey_label.setText("Hotkey: (não definida)")
        self.delay_use_global_radio.setChecked(True)
        self.group_delay_input.setValue(1.0)
        self.group_delay_input.setEnabled(False)
        self.loop_checkbox.setChecked(False)
        self.keys_list.clear()
        self.key_input.clear()
        self.key_repeats_input.setValue(1)

    def load_group_into_editor(self, group: MacroGroup) -> None:
        self.group_name_input.blockSignals(True)
        self.group_delay_input.blockSignals(True)
        self.delay_use_global_radio.blockSignals(True)
        self.delay_use_custom_radio.blockSignals(True)
        self.loop_checkbox.blockSignals(True)

        self.group_name_input.setText(group.name)

        self.hotkey_label.setText(f"Hotkey: {group.hotkey}" if group.hotkey else "Hotkey: (não definida)")

        if group.use_global_delay:
            self.delay_use_global_radio.setChecked(True)
            self.group_delay_input.setEnabled(False)
        else:
            self.delay_use_custom_radio.setChecked(True)
            self.group_delay_input.setEnabled(True)

        self.group_delay_input.setValue(float(group.delay))
        self.loop_checkbox.setChecked(bool(group.loop_enabled))

        self.keys_list.clear()
        for action in group.keys:
            self.keys_list.addItem(f"{action.key} (x{action.repeats})")

        self.group_name_input.blockSignals(False)
        self.group_delay_input.blockSignals(False)
        self.delay_use_global_radio.blockSignals(False)
        self.delay_use_custom_radio.blockSignals(False)
        self.loop_checkbox.blockSignals(False)

    @Slot()
    def on_group_name_changed(self) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return

        new_name = self.group_name_input.text().strip() or f"Grupo {index + 1}"
        if not self.group_name_input.text().strip():
            self.group_name_input.setText(new_name)

        group.name = new_name
        self._update_group_card_visual(index)

    @Slot()
    def on_group_delay_changed(self, value: float) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return
        group.delay = float(value)

    @Slot()
    def on_delay_mode_changed(self, _: bool) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return

        use_global = self.delay_use_global_radio.isChecked()
        group.use_global_delay = bool(use_global)
        self.group_delay_input.setEnabled(not use_global)

    @Slot()
    def on_group_loop_toggled(self, checked: bool) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return

        group.loop_enabled = bool(checked)
        if not checked:
            group.loop_running = False

        self._update_group_card_visual(index)

    # ------------------------------------------------------------------
    # Teclas do grupo
    # ------------------------------------------------------------------
    @Slot()
    def add_or_update_key(self) -> None:
        group_index = self._current_group_index()
        group = self._get_group(group_index)
        if group is None:
            return

        key_text = self.key_input.text().strip()
        if not key_text:
            return

        repeats = int(self.key_repeats_input.value())
        action = KeyAction(key=key_text, repeats=repeats)

        selected_row = self.keys_list.currentRow()
        if 0 <= selected_row < len(group.keys):
            group.keys[selected_row] = action
        else:
            group.keys.append(action)

        self.load_group_into_editor(group)
        self.key_input.clear()
        self.key_repeats_input.setValue(1)

    @Slot()
    def remove_selected_key(self) -> None:
        group_index = self._current_group_index()
        group = self._get_group(group_index)
        if group is None:
            return

        key_index = self.keys_list.currentRow()
        if not (0 <= key_index < len(group.keys)):
            return

        group.keys.pop(key_index)
        self.load_group_into_editor(group)

    # ------------------------------------------------------------------
    # Captura de hotkeys/teclas (em thread; retorno via Signals)
    # ------------------------------------------------------------------
    @Slot()
    def capture_group_hotkey(self) -> None:
        if self.is_capturing_group_hotkey or self.is_capturing_key or self.is_capturing_multi_hotkey:
            return
        index = self._current_group_index()
        if self._get_group(index) is None:
            return

        self.is_capturing_group_hotkey = True
        self.hotkey_label.setText("Hotkey: capturando... pressione a combinação")
        self.btn_capture_hotkey.setEnabled(False)

        def worker() -> None:
            try:
                hk = keyboard.read_hotkey(suppress=False)
            except Exception:
                hk = ""
            self.sig_group_hotkey_captured.emit(hk or "")

        threading.Thread(target=worker, daemon=True).start()

    @Slot(str)
    def _on_group_hotkey_captured_ui(self, hotkey: str) -> None:
        self.is_capturing_group_hotkey = False
        self.btn_capture_hotkey.setEnabled(True)

        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            self.hotkey_label.setText("Hotkey: (não definida)")
            return

        group.hotkey = hotkey.strip()
        self.hotkey_label.setText(f"Hotkey: {group.hotkey}" if group.hotkey else "Hotkey: (não definida)")
        self._update_group_card_visual(index)

        if self.is_listening:
            self.register_all_hotkeys()

    @Slot()
    def clear_group_hotkey(self) -> None:
        index = self._current_group_index()
        group = self._get_group(index)
        if group is None:
            return

        group.hotkey = ""
        self.hotkey_label.setText("Hotkey: (não definida)")
        self._update_group_card_visual(index)

        if self.is_listening:
            self.register_all_hotkeys()

    @Slot()
    def capture_multi_hotkey(self) -> None:
        if self.is_capturing_multi_hotkey or self.is_capturing_group_hotkey or self.is_capturing_key:
            return

        self.is_capturing_multi_hotkey = True
        self.multi_hotkey_label.setText("Hotkey global: capturando...")
        self.btn_capture_multi_hotkey.setEnabled(False)

        def worker() -> None:
            try:
                hk = keyboard.read_hotkey(suppress=False)
            except Exception:
                hk = ""
            self.sig_multi_hotkey_captured.emit(hk or "")

        threading.Thread(target=worker, daemon=True).start()

    @Slot(str)
    def _on_multi_hotkey_captured_ui(self, hotkey: str) -> None:
        self.is_capturing_multi_hotkey = False
        self.btn_capture_multi_hotkey.setEnabled(True)

        self.multi_hotkey = hotkey.strip()
        self.multi_hotkey_label.setText(
            f"Hotkey global: {self.multi_hotkey}" if self.multi_hotkey else "Hotkey global: (não definida)"
        )

        if self.is_listening:
            self.register_all_hotkeys()

    @Slot()
    def clear_multi_hotkey(self) -> None:
        self.multi_hotkey = ""
        self.multi_hotkey_label.setText("Hotkey global: (não definida)")
        if self.is_listening:
            self.register_all_hotkeys()

    @Slot()
    def capture_key_for_item(self) -> None:
        if self.is_capturing_key or self.is_capturing_group_hotkey or self.is_capturing_multi_hotkey:
            return
        if self._get_group(self._current_group_index()) is None:
            return

        self.is_capturing_key = True
        original_placeholder = self.key_input.placeholderText()
        self.key_input.setPlaceholderText("Pressione a tecla...")
        self.btn_capture_key.setEnabled(False)

        def worker() -> None:
            try:
                hk = keyboard.read_hotkey(suppress=False)
            except Exception:
                hk = ""
            self.sig_item_key_captured.emit(hk or "", original_placeholder)

        threading.Thread(target=worker, daemon=True).start()

    @Slot(str, str)
    def _on_item_key_captured_ui(self, hotkey: str, original_placeholder: str) -> None:
        self.is_capturing_key = False
        self.btn_capture_key.setEnabled(True)

        hotkey = hotkey.strip()
        if hotkey:
            self.key_input.setText(hotkey)
        self.key_input.setPlaceholderText(original_placeholder)

    # ------------------------------------------------------------------
    # Toggle geral (botões e mouse)
    # ------------------------------------------------------------------
    @Slot()
    def activate_macros(self) -> None:
        if self.is_listening:
            return

        self.is_listening = True
        self._set_status_ui("🟢 Macros ativados", "color: green; font-weight: bold;")
        self.register_all_hotkeys()

    @Slot()
    def deactivate_macros(self) -> None:
        if not self.is_listening:
            return

        self.is_listening = False
        self._set_status_ui("🔴 Macros desativados (nova sessão ao ativar)", "color: red; font-weight: bold;")

        self.unregister_all_hotkeys()

        for g in self.groups:
            g.loop_running = False

        self._clear_task_queue()

    @Slot()
    def _toggle_macros_ui(self) -> None:
        if self.is_listening:
            self.deactivate_macros()
        else:
            self.activate_macros()

    @Slot(str, str)
    def _set_status_ui(self, text: str, css: str) -> None:
        self.status_label.setText(text)
        self.status_label.setStyleSheet(css)

    def register_all_hotkeys(self) -> None:
        self.unregister_all_hotkeys()

        for index, group in enumerate(self.groups):
            hotkey_str = (group.hotkey or "").strip()
            if not hotkey_str:
                continue

            def callback(idx=index) -> None:
                self.run_macro_for_group(idx)

            try:
                hotkey_id = keyboard.add_hotkey(hotkey_str, callback)
                self.hotkey_ids.append(hotkey_id)
            except Exception as exc:
                print(f"Erro ao registrar hotkey '{hotkey_str}': {exc}")

        if self.multi_hotkey:
            try:
                multi_id = keyboard.add_hotkey(self.multi_hotkey, self.run_multi_selected_groups)
                self.hotkey_ids.append(multi_id)
            except Exception as exc:
                print(f"Erro ao registrar hotkey global '{self.multi_hotkey}': {exc}")

    def unregister_all_hotkeys(self) -> None:
        for hotkey_id in list(self.hotkey_ids):
            try:
                keyboard.remove_hotkey(hotkey_id)
            except Exception:
                pass
        self.hotkey_ids.clear()

    # ------------------------------------------------------------------
    # Mouse hook (NUNCA mexer na UI aqui; apenas emitir signal)
    # ------------------------------------------------------------------
    def _mouse_global_handler(self, event: Any) -> None:
        """
        - Botão esquerdo: usado para pausa no executor (mouse.is_pressed).
        - Botão direito (down): toggle ativar/desativar macros.
        """
        try:
            if getattr(event, "event_type", None) == "down" and getattr(event, "button", None) == "right":
                self.sig_toggle_macros_requested.emit()
        except Exception as exc:
            print(f"[ERRO] Handler global do mouse: {exc}")

    # ------------------------------------------------------------------
    # Execução simultânea
    # ------------------------------------------------------------------
    @Slot()
    def run_multi_selected_groups(self) -> None:
        if not self.is_listening:
            return

        selected = [i for i, g in enumerate(self.groups) if g.selected]
        if not selected:
            return

        for idx in selected:
            self.run_macro_for_group(idx)

    # ------------------------------------------------------------------
    # Execução por grupo
    # ------------------------------------------------------------------
    def run_macro_for_group(self, group_index: int) -> None:
        if not self.is_listening:
            return

        group = self._get_group(group_index)
        if group is None:
            return

        if group.loop_enabled:
            if group.loop_running:
                return
            group.loop_running = True
            threading.Thread(target=self._loop_group_producer, args=(group_index,), daemon=True).start()
        else:
            self._enqueue_group_sequence_once(group_index)

    def _get_group_delay(self, group: MacroGroup) -> float:
        if group.use_global_delay:
            return float(self.global_delay_input.value())
        return float(group.delay)

    def _estimate_actions_count(self, group: MacroGroup) -> int:
        return sum(max(1, int(a.repeats)) for a in group.keys) if group.keys else 0

    def _can_enqueue(self, needed: int) -> bool:
        """
        Evita que a fila cresça indefinidamente (uma causa comum de travamento).
        """
        try:
            qsize = self.task_queue.qsize()
        except NotImplementedError:
            # Em alguns ambientes, qsize pode não ser confiável
            return True
        return (qsize + needed) <= self.queue_maxsize

    def _enqueue_task(self, key: str, delay: float) -> None:
        if not self.is_listening:
            return
        try:
            self.task_queue.put({"key": key, "delay": delay}, timeout=0.2)
        except queue.Full:
            # Se a fila estiver cheia, descartamos silenciosamente para evitar travamento
            pass

    def _enqueue_group_sequence_once(self, group_index: int) -> None:
        group = self._get_group(group_index)
        if group is None:
            return

        needed = self._estimate_actions_count(group)
        if needed <= 0:
            return

        if not self._can_enqueue(needed):
            # Se apertar o hotkey repetidas vezes, isso evita travar por enfileirar demais.
            return

        delay = self._get_group_delay(group)
        for action in group.keys:
            key = (action.key or "").strip()
            repeats = max(1, int(action.repeats))
            for _ in range(repeats):
                self._enqueue_task(key, delay)

    def _loop_group_producer(self, group_index: int) -> None:
        """
        Produz tarefas em loop; o executor central é quem pressiona as teclas.
        """
        while self.executor_running:
            group = self._get_group(group_index)
            if group is None:
                break

            if (not group.loop_enabled) or (not group.loop_running):
                break

            # Se macros estiverem desativadas, aguarda reativação (sem busy-wait agressivo)
            while self.executor_running and group.loop_running and group.loop_enabled and not self.is_listening:
                time.sleep(0.05)

            if not (self.executor_running and group.loop_running and group.loop_enabled):
                break

            self._enqueue_group_sequence_once(group_index)

            delay = self._get_group_delay(group)
            seq_len = max(1, self._estimate_actions_count(group))
            total_sleep = delay * seq_len

            slept = 0.0
            step = 0.1
            while self.executor_running and slept < total_sleep:
                if not (group.loop_enabled and group.loop_running):
                    break
                time.sleep(step)
                slept += step

        group = self._get_group(group_index)
        if group is not None:
            group.loop_running = False

    # ------------------------------------------------------------------
    # Executor central
    # ------------------------------------------------------------------
    def _executor_loop(self) -> None:
        while self.executor_running:
            try:
                task = self.task_queue.get(timeout=0.1)
            except queue.Empty:
                continue

            if task is None:
                break

            try:
                key = str(task.get("key", "")).strip()
                delay = float(task.get("delay", 0.05))
            except Exception:
                self.task_queue.task_done()
                continue

            # Se sessão acabou, descarta
            if not self.is_listening:
                self.task_queue.task_done()
                continue

            # Pausa enquanto mouse esquerdo estiver pressionado
            while self.executor_running and self.is_listening and mouse.is_pressed(button="left"):
                time.sleep(0.01)

            if not self.executor_running:
                self.task_queue.task_done()
                break

            if key and self.is_listening:
                try:
                    keyboard.press_and_release(key)
                except Exception as exc:
                    print(f"Erro ao apertar tecla '{key}': {exc}")

            time.sleep(max(0.0, delay))
            self.task_queue.task_done()

    def _clear_task_queue(self) -> None:
        try:
            while True:
                _ = self.task_queue.get_nowait()
                self.task_queue.task_done()
        except queue.Empty:
            return

    # ------------------------------------------------------------------
    # Configuração
    # ------------------------------------------------------------------
    @Slot()
    def save_config(self) -> None:
        data = {
            "global_delay": float(self.global_delay_input.value()),
            "multi_hotkey": self.multi_hotkey,
            "groups": [group_to_dict(g) for g in self.groups],
        }
        try:
            with open(CONFIG_FILE, "w", encoding="utf-8") as f:
                json.dump(data, f, indent=4, ensure_ascii=False)
            self.save_status_label.setText("Configurações salvas ✔")
        except Exception as exc:
            self.save_status_label.setText("Erro ao salvar configurações")
            print("Erro ao salvar configurações:", exc)

    def load_config(self) -> None:
        if not os.path.exists(CONFIG_FILE):
            self.groups = [MacroGroup(name="Grupo 1")]
            self.multi_hotkey = ""
            self.multi_hotkey_label.setText("Hotkey global: (não definida)")
            return

        try:
            with open(CONFIG_FILE, "r", encoding="utf-8") as f:
                data = json.load(f)

            self.global_delay_input.setValue(float(data.get("global_delay", 1.0)))

            self.multi_hotkey = str(data.get("multi_hotkey", "")).strip()
            self.multi_hotkey_label.setText(
                f"Hotkey global: {self.multi_hotkey}" if self.multi_hotkey else "Hotkey global: (não definida)"
            )

            groups_raw = data.get("groups", [])
            self.groups = []
            if isinstance(groups_raw, list):
                for g in groups_raw:
                    if isinstance(g, dict):
                        self.groups.append(group_from_dict(g))

            if not self.groups:
                self.groups = [MacroGroup(name="Grupo 1")]

        except Exception as exc:
            print("Erro ao carregar configurações:", exc)
            self.groups = [MacroGroup(name="Grupo 1")]
            self.multi_hotkey = ""
            self.multi_hotkey_label.setText("Hotkey global: (não definida)")

    # ------------------------------------------------------------------
    # Fechamento
    # ------------------------------------------------------------------
    def closeEvent(self, event) -> None:  # type: ignore[override]
        try:
            self.save_config()
        except Exception:
            pass

        try:
            self.unregister_all_hotkeys()
        except Exception:
            pass

        # Para loops
        for g in self.groups:
            g.loop_running = False

        # Para executor
        self.executor_running = False
        try:
            self.task_queue.put(None, timeout=0.2)
        except Exception:
            pass

        # Tenta desregistrar hook do mouse (nem sempre disponível)
        try:
            if self._mouse_hooked and hasattr(mouse, "unhook"):
                mouse.unhook(self._mouse_global_handler)  # type: ignore[arg-type]
        except Exception:
            pass

        event.accept()



def _apply_light_palette(app: QApplication) -> None:
    """Força tema claro (Light Mode), ignorando Dark Mode do Windows."""
    app.setStyle("Fusion")
    pal = QPalette()
    # Base
    pal.setColor(QPalette.Window, QColor(245, 245, 245))
    pal.setColor(QPalette.WindowText, QColor(0, 0, 0))
    pal.setColor(QPalette.Base, QColor(255, 255, 255))
    pal.setColor(QPalette.AlternateBase, QColor(240, 240, 240))
    pal.setColor(QPalette.Text, QColor(0, 0, 0))
    pal.setColor(QPalette.Button, QColor(245, 245, 245))
    pal.setColor(QPalette.ButtonText, QColor(0, 0, 0))
    pal.setColor(QPalette.ToolTipBase, QColor(255, 255, 255))
    pal.setColor(QPalette.ToolTipText, QColor(0, 0, 0))
    pal.setColor(QPalette.Highlight, QColor(0, 120, 215))
    pal.setColor(QPalette.HighlightedText, QColor(255, 255, 255))
    # Disabled
    pal.setColor(QPalette.Disabled, QPalette.Text, QColor(120, 120, 120))
    pal.setColor(QPalette.Disabled, QPalette.ButtonText, QColor(120, 120, 120))
    app.setPalette(pal)


if __name__ == "__main__":
    app = QApplication(sys.argv)
    _apply_light_palette(app)
    window = MacroApp()
    window.show()
    sys.exit(app.exec())