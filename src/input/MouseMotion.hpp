#pragma once

struct MouseCounts {
    int x{};
    int y{};
};

class MouseMotion {
  public:
    MouseCounts step(double pitchDegrees, double yawDegrees, double degreesPerCount);
    void reset();

  private:
    double xRemainder_{};
    double yRemainder_{};
};
