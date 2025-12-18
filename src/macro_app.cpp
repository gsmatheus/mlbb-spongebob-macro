#include "macro_app.hpp"
#include <QApplication>
#include <QMessageBox>
#include <QCloseEvent>
#include <QPalette>
#include <QColor>
#include <QDebug>
#include <QStyle>
#include <QTimer>
#include <thread>
#include <chrono>

static const QString CONFIG_FILE = "macro_config.json";

MacroApp::MacroApp(QWidget* parent) : QWidget(parent), executor_(this), hotkeys_(this), mouse_hook_(this) {
  setWindowTitle("Macro por Grupos");
  resize(1100, 600);

  // sinais
  connect(&executor_, &TaskExecutor::keyReady, this, &MacroApp::onKeyReady);
  connect(&hotkeys_, &HotkeyManager::groupHotkeyTriggered, this, [this](int idx){ run_macro_for_group(idx); });
  connect(&hotkeys_, &HotkeyManager::globalHotkeyTriggered, this, &MacroApp::run_multi_selected_groups);
  connect(&mouse_hook_, &MouseHook::rightButtonDown, this, &MacroApp::toggle_macros_ui);
  connect(&keyboard_hook_, &KeyboardHook::comboPressed, this, [this](const QString& combo){
    qDebug() << "[KeyboardHook] pressed combo:" << combo;
    if (!is_listening_) return;
    const QString c = combo.trimmed().toLower();
    for (int i=0;i<(int)groups_.size();++i) {
      if (groups_[i].hotkey.trimmed().toLower() == c) {
        qDebug() << "[KeyboardHook] matched group" << i << groups_[i].name;
        run_macro_for_group(i);
      }
    }
  });
  connect(&key_capture_, &KeyCapture::captured, this, [this](const QString& combo){
    if (is_capturing_group_hotkey_) {
      is_capturing_group_hotkey_ = false;
      btn_capture_hotkey->setEnabled(true);
      const int idx = current_group_index();
      MacroGroup* group = get_group(idx);
      if (!group) { hotkey_label->setText("Hotkey: (não definida)"); return; }
      group->hotkey = combo.trimmed();
      hotkey_label->setText(group->hotkey.isEmpty() ? "Hotkey: (não definida)" : ("Hotkey: " + group->hotkey));
      refresh_group_list();
      if (is_listening_) {
        std::vector<QString> hks;
        for (auto& g : groups_) hks.push_back(g.hotkey);
        hotkeys_.registerGroupHotkeys(hks);
      }
    } else if (is_capturing_multi_hotkey_) {
      is_capturing_multi_hotkey_ = false;
      btn_capture_multi_hotkey->setEnabled(true);
      multi_hotkey_ = combo.trimmed();
      multi_hotkey_label->setText(multi_hotkey_.isEmpty() ? "Hotkey global: (não definida)" : ("Hotkey global: " + multi_hotkey_));
      if (is_listening_ && !multi_hotkey_.isEmpty()) {
        hotkeys_.registerGlobalHotkey(multi_hotkey_);
      }
    } else if (is_capturing_key_) {
      is_capturing_key_ = false;
      key_input->setText(combo.trimmed());
    }
  });

  executor_.setIsListening(&is_listening_);
  executor_.start();

  setup_ui();
  apply_base_style();

  load_config();
  refresh_group_list();
  if (!groups_.empty()) group_list->setCurrentRow(0);

  mouse_hook_.install();
  qDebug() << "[MacroApp] Initialized. Groups:" << groups_.size();
}

MacroApp::~MacroApp() {
  executor_.stop();
  mouse_hook_.uninstall();
}

void MacroApp::setup_ui() {
  auto* main_layout = new QHBoxLayout();
  setLayout(main_layout);
  main_layout->addLayout(build_left_panel(), 3);
  main_layout->addLayout(build_center_panel(), 4);
  main_layout->addLayout(build_right_panel(), 3);
}

void MacroApp::apply_base_style() {
  setStyleSheet(
    "QWidget { font-family: 'Segoe UI', Arial; font-size: 10pt; }"
    "QGroupBox { font-weight: bold; border: 1px solid #E0E0E0; border-radius: 8px; margin-top: 10px; background-color: #FFFFFF; }"
    "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 2px 6px; }"
    "QPushButton { padding: 5px 10px; border-radius: 6px; border: 1px solid #CCCCCC; background-color: #FAFAFA; }"
    "QPushButton:hover { background-color: #F0F0F0; }"
    "QListWidget { background-color: #FAFAFA; border: 1px solid #DDDDDD; border-radius: 8px; }"
    "QLabel#TitleLabel { font-size: 14px; font-weight: bold; }"
  );
}

QVBoxLayout* MacroApp::build_left_panel() {
  auto* layout = new QVBoxLayout();
  auto* title = new QLabel("Grupos");
  title->setObjectName("TitleLabel");
  layout->addWidget(title);
  group_list = new QListWidget();
  connect(group_list, &QListWidget::currentRowChanged, this, &MacroApp::on_group_selected);
  layout->addWidget(group_list);
  auto* btn_row = new QHBoxLayout();
  btn_add_group = new QPushButton("Novo grupo");
  btn_remove_group = new QPushButton("Remover grupo");
  connect(btn_add_group, &QPushButton::clicked, this, &MacroApp::add_group);
  connect(btn_remove_group, &QPushButton::clicked, this, &MacroApp::remove_group);
  btn_row->addWidget(btn_add_group);
  btn_row->addWidget(btn_remove_group);
  layout->addLayout(btn_row);
  auto* hint = new QLabel("• Use os cards para ver o estado de cada grupo.\n• O checkbox do card controla se entra na execução simultânea.");
  hint->setStyleSheet("font-size: 9pt; color: #555555;");
  layout->addWidget(hint);
  return layout;
}

QVBoxLayout* MacroApp::build_center_panel() {
  auto* layout = new QVBoxLayout();
  auto* group_box = new QGroupBox("Editor do grupo");
  auto* group_layout = new QVBoxLayout(group_box);
  // Nome
  auto* name_row = new QHBoxLayout();
  name_row->addWidget(new QLabel("Nome do grupo:"));
  group_name_input = new QLineEdit();
  connect(group_name_input, &QLineEdit::editingFinished, this, &MacroApp::on_group_name_changed);
  name_row->addWidget(group_name_input);
  group_layout->addLayout(name_row);
  // Hotkey
  auto* hotkey_row = new QHBoxLayout();
  hotkey_label = new QLabel("Hotkey: (não definida)");
  btn_capture_hotkey = new QPushButton("Capturar hotkey");
  btn_clear_hotkey = new QPushButton("Limpar");
  connect(btn_capture_hotkey, &QPushButton::clicked, this, &MacroApp::capture_group_hotkey);
  connect(btn_clear_hotkey, &QPushButton::clicked, this, &MacroApp::clear_group_hotkey);
  hotkey_row->addWidget(hotkey_label);
  hotkey_row->addWidget(btn_capture_hotkey);
  hotkey_row->addWidget(btn_clear_hotkey);
  group_layout->addLayout(hotkey_row);
  // Loop
  auto* loop_row = new QHBoxLayout();
  loop_checkbox = new QCheckBox("Executar este grupo em loop contínuo");
  connect(loop_checkbox, &QCheckBox::toggled, this, &MacroApp::on_group_loop_toggled);
  loop_row->addWidget(loop_checkbox);
  loop_row->addStretch();
  group_layout->addLayout(loop_row);
  // Delay
  auto* delay_box = new QGroupBox("Delay do grupo");
  auto* delay_layout = new QVBoxLayout(delay_box);
  delay_use_global_radio = new QRadioButton("Usar delay global");
  delay_use_custom_radio = new QRadioButton("Usar delay personalizado:");
  connect(delay_use_global_radio, &QRadioButton::toggled, this, &MacroApp::on_delay_mode_changed);
  connect(delay_use_custom_radio, &QRadioButton::toggled, this, &MacroApp::on_delay_mode_changed);
  auto* custom_row = new QHBoxLayout();
  group_delay_input = new QDoubleSpinBox();
  group_delay_input->setRange(0.01, 10.0);
  group_delay_input->setDecimals(2);
  group_delay_input->setSingleStep(0.1);
  group_delay_input->setValue(1.0);
  connect(group_delay_input, qOverload<double>(&QDoubleSpinBox::valueChanged), this, &MacroApp::on_group_delay_changed);
  custom_row->addWidget(delay_use_custom_radio);
  custom_row->addWidget(group_delay_input);
  delay_layout->addWidget(delay_use_global_radio);
  delay_layout->addLayout(custom_row);
  group_layout->addWidget(delay_box);
  // Lista de teclas
  auto* keys_title = new QLabel("Teclas do grupo (em ordem):");
  keys_title->setStyleSheet("font-weight: bold;");
  group_layout->addWidget(keys_title);
  keys_list = new QListWidget();
  group_layout->addWidget(keys_list);
  // Adicionar/editar tecla
  auto* key_box = new QGroupBox("Adicionar / Editar tecla");
  auto* key_layout = new QVBoxLayout(key_box);
  auto* key_row = new QHBoxLayout();
  key_input = new QLineEdit();
  key_input->setPlaceholderText("Tecla (ex: a, 1, ctrl+q, shift+2)");
  auto* btn_capture_key = new QPushButton("Capturar tecla");
  connect(btn_capture_key, &QPushButton::clicked, this, &MacroApp::capture_key_for_item);
  key_row->addWidget(new QLabel("Tecla:"));
  key_row->addWidget(key_input);
  key_row->addWidget(btn_capture_key);
  auto* repeats_row = new QHBoxLayout();
  key_repeats_input = new QSpinBox();
  key_repeats_input->setRange(1, 100);
  key_repeats_input->setValue(1);
  repeats_row->addWidget(new QLabel("Repetições:"));
  repeats_row->addWidget(key_repeats_input);
  auto* key_btn_row = new QHBoxLayout();
  btn_add_or_update_key = new QPushButton("Salvar tecla no grupo");
  btn_remove_key = new QPushButton("Remover selecionada");
  connect(btn_add_or_update_key, &QPushButton::clicked, this, &MacroApp::add_or_update_key);
  connect(btn_remove_key, &QPushButton::clicked, this, &MacroApp::remove_selected_key);
  key_btn_row->addWidget(btn_add_or_update_key);
  key_btn_row->addWidget(btn_remove_key);
  key_layout->addLayout(key_row);
  key_layout->addLayout(repeats_row);
  key_layout->addLayout(key_btn_row);
  group_layout->addWidget(key_box);
  layout->addWidget(group_box);
  return layout;
}

QVBoxLayout* MacroApp::build_right_panel() {
  auto* layout = new QVBoxLayout();
  auto* global_box = new QGroupBox("Configurações gerais");
  auto* global_layout = new QVBoxLayout(global_box);
  // Delay global
  auto* delay_row = new QHBoxLayout();
  delay_row->addWidget(new QLabel("Delay global padrão (s):"));
  global_delay_input = new QDoubleSpinBox();
  global_delay_input->setRange(0.01, 10.0);
  global_delay_input->setDecimals(2);
  global_delay_input->setSingleStep(0.1);
  global_delay_input->setValue(1.0);
  delay_row->addWidget(global_delay_input);
  global_layout->addLayout(delay_row);
  // Status
  status_label = new QLabel("🔴 Macros desativados");
  status_label->setAlignment(Qt::AlignCenter);
  status_label->setStyleSheet("color: red; font-weight: bold;");
  global_layout->addWidget(status_label);
  auto* btn_state_row = new QHBoxLayout();
  btn_activate = new QPushButton("Ativar macros");
  btn_deactivate = new QPushButton("Desativar macros");
  connect(btn_activate, &QPushButton::clicked, this, &MacroApp::activate_macros);
  connect(btn_deactivate, &QPushButton::clicked, this, &MacroApp::deactivate_macros);
  btn_state_row->addWidget(btn_activate);
  btn_state_row->addWidget(btn_deactivate);
  global_layout->addLayout(btn_state_row);
  // Execução simultânea
  auto* multi_box = new QGroupBox("Execução simultânea de grupos selecionados");
  auto* multi_layout = new QVBoxLayout(multi_box);
  auto* multi_hotkey_row = new QHBoxLayout();
  multi_hotkey_label = new QLabel("Hotkey global: (não definida)");
  btn_capture_multi_hotkey = new QPushButton("Capturar hotkey");
  btn_clear_multi_hotkey = new QPushButton("Limpar");
  connect(btn_capture_multi_hotkey, &QPushButton::clicked, this, &MacroApp::capture_multi_hotkey);
  connect(btn_clear_multi_hotkey, &QPushButton::clicked, this, &MacroApp::clear_multi_hotkey);
  multi_hotkey_row->addWidget(multi_hotkey_label);
  multi_hotkey_row->addWidget(btn_capture_multi_hotkey);
  multi_hotkey_row->addWidget(btn_clear_multi_hotkey);
  btn_run_selected = new QPushButton("Executar grupos selecionados agora");
  connect(btn_run_selected, &QPushButton::clicked, this, &MacroApp::run_multi_selected_groups);
  multi_layout->addLayout(multi_hotkey_row);
  multi_layout->addWidget(btn_run_selected);
  global_layout->addWidget(multi_box);
  // Salvar
  btn_save_config = new QPushButton("Salvar configurações");
  connect(btn_save_config, &QPushButton::clicked, this, &MacroApp::save_config);
  global_layout->addWidget(btn_save_config);
  save_status_label = new QLabel("");
  save_status_label->setAlignment(Qt::AlignCenter);
  global_layout->addWidget(save_status_label);
  auto* info_label = new QLabel("Dicas:\n• Hotkeys por grupo + hotkey global.\n• Loop por grupo se quiser repetição infinita.\n• Checkbox dos cards define quem entra na execução simultânea.\n\nPausa: segure o botão ESQUERDO do mouse.\nToggle geral: clique com o botão DIREITO do mouse.\nDesativar macros = nova sessão (zera fila e loops).");
  info_label->setWordWrap(true);
  info_label->setStyleSheet("font-size: 9pt; color: #555555;");
  global_layout->addWidget(info_label);
  global_layout->addStretch();
  layout->addWidget(global_box);
  return layout;
}

int MacroApp::current_group_index() const { return group_list ? group_list->currentRow() : -1; }
MacroGroup* MacroApp::get_group(int index) { return (index >= 0 && index < (int)groups_.size()) ? &groups_[index] : nullptr; }

void MacroApp::add_group() {
  groups_.push_back(MacroGroup{ .name = QString("Grupo %1").arg(groups_.size() + 1) });
  refresh_group_list();
  group_list->setCurrentRow((int)groups_.size()-1);
}

void MacroApp::remove_group() {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  auto confirm = QMessageBox::question(this, "Remover grupo", QString("Tem certeza que deseja remover o grupo '%1'?").arg(group->name),
                                       QMessageBox::Yes | QMessageBox::No);
  if (confirm == QMessageBox::No) return;
  groups_.erase(groups_.begin() + index);
  refresh_group_list();
  if (is_listening_) {
    // re-registra hotkeys
    std::vector<QString> hks;
    for (auto& g : groups_) hks.push_back(g.hotkey);
    hotkeys_.registerGroupHotkeys(hks);
  }
}

void MacroApp::refresh_group_list() {
  group_list->blockSignals(true);
  group_list->clear();
  group_cards_.clear();
  for (int idx=0; idx<(int)groups_.size(); ++idx) {
    auto* item = new QListWidgetItem();
    auto* card_container = create_group_card(idx, groups_[idx]);
    item->setSizeHint(card_container->sizeHint());
    group_list->addItem(item);
    group_list->setItemWidget(item, card_container);
    group_cards_.push_back(card_container);
  }
  group_list->blockSignals(false);
}

QWidget* MacroApp::create_group_card(int index, const MacroGroup& group) {
  auto* container = new QWidget();
  auto* container_layout = new QVBoxLayout(container);
  container_layout->setContentsMargins(0,0,0,0);
  auto* card = new QWidget();
  auto* card_layout = new QVBoxLayout(card);
  card_layout->setContentsMargins(10,6,10,6);
  auto* top_row = new QHBoxLayout();
  auto* select_cb = new QCheckBox("Selecionar para execução simultânea");
  select_cb->setChecked(group.selected);
  connect(select_cb, &QCheckBox::toggled, this, [this,index](bool checked){ on_group_select_toggled(index, checked); });
  top_row->addWidget(select_cb);
  top_row->addStretch();
  card_layout->addLayout(top_row);
  auto* middle_row = new QHBoxLayout();
  auto* name_label = new QLabel(group.name.isEmpty() ? "Grupo" : group.name);
  name_label->setStyleSheet("font-weight: bold;");
  const QString hotkey_text = group.hotkey.isEmpty() ? "Hotkey: -" : ("Hotkey: " + group.hotkey);
  const QString loop_text = group.loop_enabled ? "Loop: ON" : "Loop: OFF";
  auto* hotkey_label_card = new QLabel(hotkey_text);
  auto* loop_label = new QLabel(loop_text);
  loop_label->setStyleSheet("color: #555555;");
  middle_row->addWidget(name_label);
  middle_row->addStretch();
  middle_row->addWidget(hotkey_label_card);
  middle_row->addWidget(loop_label);
  card_layout->addLayout(middle_row);
  apply_card_background(card, group.selected);
  auto* divider = new QWidget();
  divider->setFixedHeight(1);
  divider->setStyleSheet("background-color: #E0E0E0; margin-left: 8px; margin-right: 8px;");
  container_layout->addWidget(card);
  container_layout->addWidget(divider);
  card->setProperty("select_cb", QVariant::fromValue<void*>(select_cb));
  card->setProperty("name_label", QVariant::fromValue<void*>(name_label));
  card->setProperty("hotkey_label", QVariant::fromValue<void*>(hotkey_label_card));
  card->setProperty("loop_label", QVariant::fromValue<void*>(loop_label));
  return container;
}

void MacroApp::apply_card_background(QWidget* card, bool selected) {
  card->setStyleSheet(selected ? "background-color: #E8F5E9; border-radius: 6px;" : "background-color: #FFFFFF; border-radius: 6px;");
}

void MacroApp::update_group_card_visual(int index) {
  MacroGroup* group = get_group(index);
  if (!group || index >= (int)group_cards_.size()) return;
  QWidget* card_container = group_cards_[index];
  QWidget* card = card_container->layout()->itemAt(0)->widget();
  apply_card_background(card, group->selected);
}

void MacroApp::on_group_select_toggled(int index, bool checked) {
  MacroGroup* group = get_group(index);
  if (!group) return;
  group->selected = checked;
  update_group_card_visual(index);
}

void MacroApp::on_group_selected(int index) {
  MacroGroup* group = get_group(index);
  if (!group) {
    clear_group_editor();
    return;
  }
  load_group_into_editor(*group);
}

void MacroApp::clear_group_editor() {
  group_name_input->clear();
  hotkey_label->setText("Hotkey: (não definida)");
  delay_use_global_radio->setChecked(true);
  group_delay_input->setValue(1.0);
  group_delay_input->setEnabled(false);
  loop_checkbox->setChecked(false);
  keys_list->clear();
  key_input->clear();
  key_repeats_input->setValue(1);
}

void MacroApp::load_group_into_editor(const MacroGroup& group) {
  group_name_input->blockSignals(true);
  group_delay_input->blockSignals(true);
  delay_use_global_radio->blockSignals(true);
  delay_use_custom_radio->blockSignals(true);
  loop_checkbox->blockSignals(true);
  group_name_input->setText(group.name);
  hotkey_label->setText(group.hotkey.isEmpty() ? "Hotkey: (não definida)" : ("Hotkey: " + group.hotkey));
  if (group.use_global_delay) {
    delay_use_global_radio->setChecked(true);
    group_delay_input->setEnabled(false);
  } else {
    delay_use_custom_radio->setChecked(true);
    group_delay_input->setEnabled(true);
  }
  group_delay_input->setValue(group.delay);
  loop_checkbox->setChecked(group.loop_enabled);
  keys_list->clear();
  for (const auto& action : group.keys) {
    keys_list->addItem(QString("%1 (x%2)").arg(action.key).arg(action.repeats));
  }
  group_name_input->blockSignals(false);
  group_delay_input->blockSignals(false);
  delay_use_global_radio->blockSignals(false);
  delay_use_custom_radio->blockSignals(false);
  loop_checkbox->blockSignals(false);
}

void MacroApp::on_group_name_changed() {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  QString new_name = group_name_input->text().trimmed();
  if (new_name.isEmpty()) new_name = QString("Grupo %1").arg(index+1);
  if (group_name_input->text().trimmed().isEmpty()) group_name_input->setText(new_name);
  group->name = new_name;
  refresh_group_list();
}

void MacroApp::on_group_delay_changed(double value) {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  group->delay = value;
}

void MacroApp::on_delay_mode_changed(bool) {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  const bool use_global = delay_use_global_radio->isChecked();
  group->use_global_delay = use_global;
  group_delay_input->setEnabled(!use_global);
}

void MacroApp::on_group_loop_toggled(bool checked) {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  group->loop_enabled = checked;
  if (!checked) group->loop_running = false;
  refresh_group_list();
}

void MacroApp::add_or_update_key() {
  const int group_index = current_group_index();
  MacroGroup* group = get_group(group_index);
  if (!group) return;
  const QString key_text = key_input->text().trimmed();
  if (key_text.isEmpty()) return;
  const int repeats = key_repeats_input->value();
  KeyAction action{ key_text, repeats };
  const int selected_row = keys_list->currentRow();
  if (selected_row >= 0 && selected_row < (int)group->keys.size()) {
    group->keys[selected_row] = action;
  } else {
    group->keys.push_back(action);
  }
  load_group_into_editor(*group);
  key_input->clear();
  key_repeats_input->setValue(1);
}

void MacroApp::remove_selected_key() {
  const int group_index = current_group_index();
  MacroGroup* group = get_group(group_index);
  if (!group) return;
  const int key_index = keys_list->currentRow();
  if (!(key_index >= 0 && key_index < (int)group->keys.size())) return;
  group->keys.erase(group->keys.begin() + key_index);
  load_group_into_editor(*group);
}

void MacroApp::activate_macros() {
  if (is_listening_) return;
  is_listening_ = true;
  set_status_ui("🟢 Macros ativados", "color: green; font-weight: bold;");
  qDebug() << "[MacroApp] Activate macros";
  // registrar hotkeys
  std::vector<QString> hks;
  for (auto& g : groups_) hks.push_back(g.hotkey);
  hotkeys_.registerGroupHotkeys(hks);
  if (!multi_hotkey_.isEmpty()) {
    hotkeys_.registerGlobalHotkey(multi_hotkey_);
  }
  keyboard_hook_.install();
}

void MacroApp::deactivate_macros() {
  if (!is_listening_) return;
  is_listening_ = false;
  set_status_ui("🔴 Macros desativados (nova sessão ao ativar)", "color: red; font-weight: bold;");
  qDebug() << "[MacroApp] Deactivate macros";
  hotkeys_.unregisterAll();
  for (auto& g : groups_) g.loop_running = false;
  executor_.clear();
  keyboard_hook_.uninstall();
}

void MacroApp::toggle_macros_ui() {
  if (is_listening_) deactivate_macros(); else activate_macros();
}

void MacroApp::set_status_ui(const QString& text, const QString& css) {
  status_label->setText(text);
  status_label->setStyleSheet(css);
}

void MacroApp::capture_group_hotkey() {
  if (is_capturing_group_hotkey_ || is_capturing_key_ || is_capturing_multi_hotkey_) return;
  const int index = current_group_index();
  if (!get_group(index)) return;
  is_capturing_group_hotkey_ = true;
  hotkey_label->setText("Hotkey: capturando... pressione a combinação");
  btn_capture_hotkey->setEnabled(false);
  key_capture_.startOnce();
}

void MacroApp::on_group_hotkey_captured_ui(const QString& hotkey) {
  // não utilizado na simplificação acima
}

void MacroApp::clear_group_hotkey() {
  const int index = current_group_index();
  MacroGroup* group = get_group(index);
  if (!group) return;
  group->hotkey.clear();
  hotkey_label->setText("Hotkey: (não definida)");
  refresh_group_list();
  if (is_listening_) {
    std::vector<QString> hks;
    for (auto& g : groups_) hks.push_back(g.hotkey);
    hotkeys_.registerGroupHotkeys(hks);
  }
}

void MacroApp::capture_multi_hotkey() {
  if (is_capturing_multi_hotkey_ || is_capturing_group_hotkey_ || is_capturing_key_) return;
  is_capturing_multi_hotkey_ = true;
  multi_hotkey_label->setText("Hotkey global: capturando...");
  btn_capture_multi_hotkey->setEnabled(false);
  key_capture_.startOnce();
}

void MacroApp::on_multi_hotkey_captured_ui(const QString& hotkey) {
  // não utilizado na simplificação acima
}

void MacroApp::clear_multi_hotkey() {
  multi_hotkey_.clear();
  multi_hotkey_label->setText("Hotkey global: (não definida)");
  if (is_listening_) {
    hotkeys_.registerGlobalHotkey(multi_hotkey_);
  }
}

void MacroApp::capture_key_for_item() {
  if (is_capturing_key_ || is_capturing_group_hotkey_ || is_capturing_multi_hotkey_) return;
  if (!get_group(current_group_index())) return;
  is_capturing_key_ = true;
  const QString original_placeholder = key_input->placeholderText();
  key_input->setPlaceholderText("Pressione a tecla...");
  connect(&key_capture_, &KeyCapture::captured, this, [this, original_placeholder](const QString&){
    key_input->setPlaceholderText(original_placeholder);
  });
  key_capture_.startOnce();
}

void MacroApp::on_item_key_captured_ui(const QString& hotkey, const QString& original_placeholder) {
  // não utilizado na simplificação acima
}

void MacroApp::run_multi_selected_groups() {
  if (!is_listening_) return;
  qDebug() << "[MacroApp] Run multi selected groups";
  std::vector<int> selected;
  for (int i=0;i<(int)groups_.size();++i) if (groups_[i].selected) selected.push_back(i);
  if (selected.empty()) return;
  for (int idx : selected) run_macro_for_group(idx);
}

double MacroApp::get_group_delay(const MacroGroup& group) const {
  return group.use_global_delay ? global_delay_input->value() : group.delay;
}

int MacroApp::estimate_actions_count(const MacroGroup& group) const {
  int sum = 0;
  for (const auto& a : group.keys) sum += std::max(1, a.repeats);
  return sum;
}

bool MacroApp::can_enqueue(int needed) const {
  Q_UNUSED(needed);
  return true; // TaskExecutor já limita silenciosamente
}

void MacroApp::enqueue_group_sequence_once(int group_index) {
  MacroGroup* group = get_group(group_index);
  if (!group) return;
  const int needed = estimate_actions_count(*group);
  if (needed <= 0) return;
  if (!can_enqueue(needed)) return;
  const double delay = get_group_delay(*group);
  qDebug() << "[MacroApp] Enqueue group sequence" << group->name << "actions:" << needed << "delay:" << delay;
  for (const auto& action : group->keys) {
    const QString key = action.key.trimmed();
    const int repeats = std::max(1, action.repeats);
    for (int i=0;i<repeats;++i) {
      executor_.enqueue(TaskItem{ key, delay });
    }
  }
}

void MacroApp::start_loop_group_producer(int group_index) {
  std::thread([this, group_index]{
    loop_group_producer(group_index);
  }).detach();
}

void MacroApp::loop_group_producer(int group_index) {
  while (true) {
    MacroGroup* group = get_group(group_index);
    if (!group) break;
    if (!group->loop_enabled || !group->loop_running) break;
    while (group->loop_running && group->loop_enabled && !is_listening_) {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    if (!(group->loop_enabled && group->loop_running)) break;
    enqueue_group_sequence_once(group_index);
    const double delay = get_group_delay(*group);
    const int seq_len = std::max(1, estimate_actions_count(*group));
    const int total_sleep_ms = static_cast<int>(delay * seq_len * 1000.0);
    int slept = 0;
    const int step = 100;
    while (slept < total_sleep_ms) {
      if (!(group->loop_enabled && group->loop_running)) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(step));
      slept += step;
    }
  }
  MacroGroup* group = get_group(group_index);
  if (group) group->loop_running = false;
}

void MacroApp::run_macro_for_group(int group_index) {
  if (!is_listening_) return;
  MacroGroup* group = get_group(group_index);
  if (!group) return;
  qDebug() << "[MacroApp] Run group" << group_index << group->name << "loop:" << group->loop_enabled;
  if (group->loop_enabled) {
    if (group->loop_running) return;
    group->loop_running = true;
    start_loop_group_producer(group_index);
  } else {
    enqueue_group_sequence_once(group_index);
  }
}

void MacroApp::onKeyReady(const QString& key, double delay) {
  Q_UNUSED(delay);
  if (key.isEmpty() || !is_listening_) return;
  qDebug() << "[Executor] keyReady:" << key << "delay:" << delay;
  pressAndRelease(key);
}

void MacroApp::save_config() {
  AppConfig cfg;
  cfg.global_delay = global_delay_input->value();
  cfg.multi_hotkey = multi_hotkey_;
  cfg.groups = groups_;
  const bool ok = saveConfig(CONFIG_FILE, cfg);
  if (ok) save_status_label->setText("Configurações salvas ✔");
  else {
    save_status_label->setText("Erro ao salvar configurações");
  }
  qDebug() << "[MacroApp] save_config ok?" << ok << "global_delay" << cfg.global_delay << "multi_hotkey" << cfg.multi_hotkey;
}

void MacroApp::load_config() {
  AppConfig cfg = loadConfig(CONFIG_FILE);
  global_delay_input->setValue(cfg.global_delay);
  multi_hotkey_ = cfg.multi_hotkey;
  multi_hotkey_label->setText(multi_hotkey_.isEmpty() ? "Hotkey global: (não definida)" : ("Hotkey global: " + multi_hotkey_));
  groups_ = std::move(cfg.groups);
  if (groups_.empty()) groups_.push_back(MacroGroup{ .name = "Grupo 1" });
  qDebug() << "[MacroApp] load_config global_delay" << global_delay_input->value() << "multi_hotkey" << multi_hotkey_ << "groups" << groups_.size();
}

void MacroApp::closeEvent(QCloseEvent* event) {
  save_config();
  hotkeys_.unregisterAll();
  for (auto& g : groups_) g.loop_running = false;
  executor_.stop();
  mouse_hook_.uninstall();
  event->accept();
}
