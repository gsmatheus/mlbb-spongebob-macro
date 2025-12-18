#pragma once

#include "macro_model.hpp"
#include "json_io.hpp"
#include "task_executor.hpp"
#include "hotkey_manager.hpp"
#include "mouse_hook.hpp"
#include "key_injector.hpp"
#include "key_capture.hpp"
#include "keyboard_hook.hpp"
#include <QWidget>
#include <QListWidget>
#include <QLabel>
#include <QLineEdit>
#include <QDoubleSpinBox>
#include <QSpinBox>
#include <QCheckBox>
#include <QRadioButton>
#include <QPushButton>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QVBoxLayout>
#include <atomic>

class MacroApp : public QWidget {
  Q_OBJECT
public:
  explicit MacroApp(QWidget* parent = nullptr);
  ~MacroApp();

protected:
  void closeEvent(QCloseEvent* event) override;

private slots:
  void add_group();
  void remove_group();
  void on_group_selected(int index);
  void on_group_select_toggled(int index, bool checked);
  void on_group_name_changed();
  void on_group_delay_changed(double value);
  void on_delay_mode_changed(bool);
  void on_group_loop_toggled(bool checked);
  void add_or_update_key();
  void remove_selected_key();

  void activate_macros();
  void deactivate_macros();
  void toggle_macros_ui();
  void set_status_ui(const QString& text, const QString& css);

  void capture_group_hotkey();
  void on_group_hotkey_captured_ui(const QString& hotkey);
  void clear_group_hotkey();

  void capture_multi_hotkey();
  void on_multi_hotkey_captured_ui(const QString& hotkey);
  void clear_multi_hotkey();

  void capture_key_for_item();
  void on_item_key_captured_ui(const QString& hotkey, const QString& original_placeholder);

  void run_multi_selected_groups();
  void run_macro_for_group(int group_index);

  void onKeyReady(const QString& key, double delay);
  void save_config();
  void load_config();

private:
  void setup_ui();
  void apply_base_style();
  QVBoxLayout* build_left_panel();
  QVBoxLayout* build_center_panel();
  QVBoxLayout* build_right_panel();

  int current_group_index() const;
  MacroGroup* get_group(int index);
  void refresh_group_list();
  QWidget* create_group_card(int index, const MacroGroup& group);
  void apply_card_background(QWidget* card, bool selected);
  void update_group_card_visual(int index);
  void clear_group_editor();
  void load_group_into_editor(const MacroGroup& group);
  double get_group_delay(const MacroGroup& group) const;
  int estimate_actions_count(const MacroGroup& group) const;
  bool can_enqueue(int needed) const;
  void enqueue_group_sequence_once(int group_index);
  void start_loop_group_producer(int group_index);

  // UI
  QListWidget* group_list{nullptr};
  QPushButton* btn_add_group{nullptr};
  QPushButton* btn_remove_group{nullptr};
  QLineEdit* group_name_input{nullptr};
  QLabel* hotkey_label{nullptr};
  QPushButton* btn_capture_hotkey{nullptr};
  QPushButton* btn_clear_hotkey{nullptr};
  QCheckBox* loop_checkbox{nullptr};
  QRadioButton* delay_use_global_radio{nullptr};
  QRadioButton* delay_use_custom_radio{nullptr};
  QDoubleSpinBox* group_delay_input{nullptr};
  QListWidget* keys_list{nullptr};
  QLineEdit* key_input{nullptr};
  QSpinBox* key_repeats_input{nullptr};
  QPushButton* btn_add_or_update_key{nullptr};
  QPushButton* btn_remove_key{nullptr};

  QDoubleSpinBox* global_delay_input{nullptr};
  QLabel* status_label{nullptr};
  QPushButton* btn_activate{nullptr};
  QPushButton* btn_deactivate{nullptr};
  QLabel* multi_hotkey_label{nullptr};
  QPushButton* btn_capture_multi_hotkey{nullptr};
  QPushButton* btn_clear_multi_hotkey{nullptr};
  QPushButton* btn_run_selected{nullptr};
  QPushButton* btn_save_config{nullptr};
  QLabel* save_status_label{nullptr};

  // Estado
  std::vector<MacroGroup> groups_;
  std::vector<QWidget*> group_cards_;
  std::atomic<bool> is_listening_{false};
  bool is_capturing_group_hotkey_{false};
  bool is_capturing_key_{false};
  bool is_capturing_multi_hotkey_{false};
  QString multi_hotkey_{""};

  // Infra
  TaskExecutor executor_;
  HotkeyManager hotkeys_;
  MouseHook mouse_hook_;
  KeyCapture key_capture_;
  KeyboardHook keyboard_hook_;

  // Threads
  void loop_group_producer(int group_index);
};
