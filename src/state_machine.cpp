#include "state_machine.h"

#include "config.h"

void ParkingStateMachine::begin(uint32_t nowMs) {
  state_ = SpotState::Boot;
  stateSinceMs_ = nowMs;
  candidate_ = Candidate::Unknown;
  candidateSinceMs_ = nowMs;
}

StateResult ParkingStateMachine::transitionTo(SpotState next, uint32_t nowMs) {
  StateResult result;
  result.changed = state_ != next;
  if (result.changed) {
    state_ = next;
    stateSinceMs_ = nowMs;
  }
  result.state = state_;
  result.stateSinceMs = stateSinceMs_;
  return result;
}

void ParkingStateMachine::noteCandidate(Candidate candidate, uint32_t nowMs) {
  if (candidate_ != candidate) {
    candidate_ = candidate;
    candidateSinceMs_ = nowMs;
  }
}

StateResult ParkingStateMachine::update(const DetectionResult& detection,
                                        uint32_t nowMs) {
  noteCandidate(detection.candidate, nowMs);

  if (detection.fault) {
    return transitionTo(SpotState::Fault, nowMs);
  }

  if (detection.calibrating) {
    return transitionTo(SpotState::Calibrating, nowMs);
  }

  if (state_ == SpotState::Boot || state_ == SpotState::Fault ||
      state_ == SpotState::Calibrating) {
    return transitionTo(SpotState::Free, nowMs);
  }

  switch (state_) {
    case SpotState::Free:
      if (detection.candidate == Candidate::Occupied) {
        return transitionTo(SpotState::Detecting, nowMs);
      }
      break;

    case SpotState::Detecting:
      if (detection.candidate == Candidate::Occupied &&
          nowMs - stateSinceMs_ >= cfg::OCCUPY_CONFIRM_MS) {
        return transitionTo(SpotState::Occupied, nowMs);
      }
      if (detection.candidate == Candidate::Free &&
          nowMs - candidateSinceMs_ >= cfg::DETECT_TO_FREE_MS) {
        return transitionTo(SpotState::Free, nowMs);
      }
      break;

    case SpotState::Occupied:
      if (detection.candidate == Candidate::Free) {
        return transitionTo(SpotState::Leaving, nowMs);
      }
      break;

    case SpotState::Leaving:
      if (detection.candidate == Candidate::Occupied) {
        return transitionTo(SpotState::Occupied, nowMs);
      }
      if (detection.candidate == Candidate::Free &&
          nowMs - stateSinceMs_ >= cfg::FREE_CONFIRM_MS) {
        return transitionTo(SpotState::Free, nowMs);
      }
      if (detection.candidate == Candidate::Unknown &&
          nowMs - candidateSinceMs_ >= cfg::UNKNOWN_TIMEOUT_MS) {
        return transitionTo(SpotState::Occupied, nowMs);
      }
      break;

    case SpotState::Boot:
    case SpotState::Calibrating:
    case SpotState::Fault:
      break;
  }

  StateResult result;
  result.state = state_;
  result.stateSinceMs = stateSinceMs_;
  return result;
}

