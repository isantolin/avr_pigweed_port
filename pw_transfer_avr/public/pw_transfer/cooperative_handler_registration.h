// Copyright 2026 The Pigweed Authors
// Licensed under the Apache License, Version 2.0. See LICENSE.

#pragma once

#include "pw_transfer/handler.h"
#include "pw_transfer/transfer.h"
#include "pw_transfer/transfer_thread.h"

namespace pw::transfer {

/// Tracks a handler registration and drains the cooperative queue around
/// service mutations so the handler cannot outlive a queued registration.
class CooperativeHandlerRegistration final {
 public:
  bool Attach(Handler& handler,
              TransferService& service,
              TransferThread& thread) {
    if (service_ == &service && handler_ == &handler && thread_ == &thread) {
      return true;
    }
    DetachRegisteredHandler();
    thread.WaitUntilEventIsProcessed();
    if (!service.RegisterHandler(handler)) {
      return false;
    }
    thread.WaitUntilEventIsProcessed();
    service_ = &service;
    handler_ = &handler;
    thread_ = &thread;
    return true;
  }

  void Detach(Handler& handler) {
    if (handler_ != &handler) {
      return;
    }
    DetachRegisteredHandler();
  }

  bool DetachFrom(Handler& handler, const TransferService& service) {
    if (service_ != &service || handler_ != &handler) {
      return false;
    }
    DetachRegisteredHandler();
    return true;
  }

  bool IsAttached() const { return service_ != nullptr; }

  bool IsAttachedTo(const TransferService& service) const {
    return service_ == &service;
  }

 private:
  void DetachRegisteredHandler() {
    if (service_ == nullptr) {
      return;
    }
    TransferService* const service = service_;
    Handler* const handler = handler_;
    TransferThread* const thread = thread_;
    service_ = nullptr;
    handler_ = nullptr;
    thread_ = nullptr;
    thread->WaitUntilEventIsProcessed();
    (void)service->UnregisterHandler(*handler);
    thread->WaitUntilEventIsProcessed();
  }

  TransferService* service_ = nullptr;
  Handler* handler_ = nullptr;
  TransferThread* thread_ = nullptr;
};

}  // namespace pw::transfer
