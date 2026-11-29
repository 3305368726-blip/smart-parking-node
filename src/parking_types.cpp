#include "parking_types.h"

const char* toString(SpotState state) {
  switch (state) {
    case SpotState::Boot:
      return "boot";
    case SpotState::Calibrating:
      return "calibrating";
    case SpotState::Free:
      return "free";
    case SpotState::Detecting:
      return "detecting";
    case SpotState::Occupied:
      return "occupied";
    case SpotState::Leaving:
      return "leaving";
    case SpotState::Fault:
      return "fault";
  }
  return "unknown";
}

const char* toString(Candidate candidate) {
  switch (candidate) {
    case Candidate::Free:
      return "free";
    case Candidate::Occupied:
      return "occupied";
    case Candidate::Unknown:
      return "unknown";
  }
  return "unknown";
}

const char* toString(MagnetometerType type) {
  switch (type) {
    case MagnetometerType::Hmc5883l:
      return "HMC5883L";
    case MagnetometerType::Qmc5883p:
      return "QMC5883P";
    case MagnetometerType::None:
      return "none";
  }
  return "none";
}

