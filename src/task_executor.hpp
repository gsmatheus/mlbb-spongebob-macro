#pragma once

/*
 Executor central:
 - Fila limitada com backpressure (evita crescimento infinito).
 - Thread consumidora que pressiona teclas e respeita delays.
 - Pausa enquanto botão esquerdo do mouse estiver pressionado.
*/

#include <QObject>
#include <QString>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <atomic>
#include <thread>

struct TaskItem {
  QString key;
  double delay{0.05};
};

class TaskExecutor : public QObject {
  Q_OBJECT
public:
  explicit TaskExecutor(QObject* parent = nullptr);
  ~TaskExecutor();

  void start();
  void stop();

  void setMaxSize(size_t maxsize);
  bool enqueue(const TaskItem& item);
  void clear();

  void setIsListening(std::atomic<bool>* flag);

signals:
  void keyReady(const QString& key, double delay);

private:
  void run();
  bool canEnqueue(size_t needed) const;

  std::queue<TaskItem> queue_;
  mutable std::mutex mtx_;
  std::condition_variable cv_;
  std::atomic<bool> running_{false};
  std::thread thread_;
  size_t maxsize_{3000};
  std::atomic<bool>* is_listening_{nullptr};
};
