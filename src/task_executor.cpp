#include "task_executor.hpp"
#include <QCoreApplication>
#include <QDebug>
#include <windows.h>
#include <chrono>
#include <thread>

TaskExecutor::TaskExecutor(QObject* parent) : QObject(parent) {}
TaskExecutor::~TaskExecutor() { stop(); }

void TaskExecutor::setMaxSize(size_t maxsize) { maxsize_ = maxsize; }

void TaskExecutor::setIsListening(std::atomic<bool>* flag) { is_listening_ = flag; }

void TaskExecutor::start() {
  if (running_) return;
  running_ = true;
  thread_ = std::thread(&TaskExecutor::run, this);
}

void TaskExecutor::stop() {
  if (!running_) return;
  running_ = false;
  cv_.notify_all();
  if (thread_.joinable()) thread_.join();
}

bool TaskExecutor::canEnqueue(size_t needed) const {
  std::lock_guard<std::mutex> lock(mtx_);
  return (queue_.size() + needed) <= maxsize_;
}

bool TaskExecutor::enqueue(const TaskItem& item) {
  if (!running_) return false;
  {
    std::lock_guard<std::mutex> lock(mtx_);
    if (queue_.size() >= maxsize_) {
      qDebug() << "[Executor] queue full, dropping" << item.key;
      return false; // silencioso, paridade com Python
    }
    queue_.push(item);
    qDebug() << "[Executor] enqueued" << item.key << "delay" << item.delay << "size" << queue_.size();
  }
  cv_.notify_one();
  return true;
}

void TaskExecutor::clear() {
  std::lock_guard<std::mutex> lock(mtx_);
  while (!queue_.empty()) queue_.pop();
}

static bool isLeftMousePressed() {
  return (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;
}

void TaskExecutor::run() {
  while (running_) {
    TaskItem item;
    {
      std::unique_lock<std::mutex> lock(mtx_);
      cv_.wait_for(lock, std::chrono::milliseconds(100), [&]{ return !queue_.empty() || !running_; });
      if (!running_) break;
      if (queue_.empty()) continue;
      item = queue_.front();
      queue_.pop();
      qDebug() << "[Executor] dequeued" << item.key << "remaining" << queue_.size();
    }

    if (!is_listening_ || !(*is_listening_)) {
      qDebug() << "[Executor] not listening, discarding";
      // descarta tarefa se sessão desativada
      continue;
    }

    while (running_ && is_listening_ && (*is_listening_) && isLeftMousePressed()) {
      qDebug() << "[Executor] paused by left mouse";
      std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    if (!running_) break;

    if (is_listening_ && (*is_listening_)) {
      qDebug() << "[Executor] emitting keyReady" << item.key << "delay" << item.delay;
      emit keyReady(item.key, item.delay);
    }
    // delay
    const int ms = static_cast<int>(std::max(0.0, item.delay) * 1000.0);
    std::this_thread::sleep_for(std::chrono::milliseconds(ms));
  }
}
