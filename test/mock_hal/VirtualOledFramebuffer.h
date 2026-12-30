#pragma once

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "BanditUiModel.h"

// Minimal 128x64 monochrome OLED framebuffer with 5x7 ASCII font, ASCII-art renderer,
// and self-contained pure-C++ PNG writer (zero external libraries).
class VirtualOledFramebuffer : public IBanditCanvas {
public:
  static constexpr int WIDTH = 128;
  static constexpr int HEIGHT = 64;
  static constexpr size_t BUF_SIZE = (WIDTH * HEIGHT) / 8;

  VirtualOledFramebuffer();

  void clear() override;
  void setCursor(int x, int y) override;
  void setTextSize(int sz) override;
  void setColor(bool white) override;
  void print(const char* str) override;
  void drawRect(int x, int y, int w, int h) override;
  void fillRect(int x, int y, int w, int h) override;
  void drawTextCentered(int midX, int y, const char* str) override;
  int width() const override { return WIDTH; }
  int height() const override { return HEIGHT; }

  void setPixel(int x, int y, bool on);
  bool getPixel(int x, int y) const;
  const uint8_t* rawBuffer() const { return _fb; }

  std::string toAsciiArt(bool unicodeHalfBlocks = true) const;
  bool writePng(const char* path, int scale = 4) const;

private:
  uint8_t _fb[BUF_SIZE];
  int _cursorX;
  int _cursorY;
  int _textSize;
  bool _colorWhite;

  void drawChar(int x, int y, char c);
};
