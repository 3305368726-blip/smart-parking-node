#pragma once

#include <Arduino.h>

#include "parking_types.h"

class ParkingStateMachine {
 public:
  void begin(uint32_t nowMs);
  StateResult update(const DetectionResult& detection, uint32_t nowMs);

  SpotState state() const { return state_; }
  uint32_t stateSinceMs() const { return stateSinceMs_; }

 private:
  StateResult transitionTo(SpotState next, uint32_t nowMs);
  void noteCandidate(Candidate candidate, uint32_t nowMs);

  SpotState state_ = SpotState::Boot;
  uint32_t stateSinceMs_ = 0;
  Candidate candidate_ = Candidate::Unknown;
  uint32_t candidateSinceMs_ = 0;
};

