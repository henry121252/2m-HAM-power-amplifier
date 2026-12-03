/*
 * Anglas_OLED_I2C.h
 *
 * Bit-Banged Software I2C Driver for 0.91" 128x32 SSD1306 OLED on CH32V203
 */

#ifndef INC_ANGLAS_OLED_I2C_H_
#define INC_ANGLAS_OLED_I2C_H_

#include "ch32v20x.h"

/* Master Software I2C Pin Configuration (Same pins as schematic J4) ---------*/
#define OLED_I2C_PORT      GPIOA
#define SOFT_SCL_PIN       GPIO_Pin_10  // PA10 -> SCL
#define SOFT_SDA_PIN       GPIO_Pin_9   // PA9  -> SDA

/* SSD1306 Configuration -----------------------------------------------------*/
#define OLED_I2C_ADDR      0x3C         // Default 7-bit SSD1306 I2C address
#define OLED_WIDTH         128
#define OLED_HEIGHT        32
#define OLED_PAGES         4            // 32 pixels / 8 rows per page = 4 pages
#define OLED_CHARS_PER_ROW 21           // 128 / 6 px per char = 21 chars

/* Function Prototypes -------------------------------------------------------*/
void OLED_Init(void);
void OLED_Clear(void);
void OLED_SetCursor(uint8_t page, uint8_t col_px);
void OLED_WriteChar(char c);
void OLED_WriteString(uint8_t row, uint8_t col_char, const char *str);
void OLED_WriteRow(uint8_t row, const char *str); // Flicker-free full-row writer

#endif /* INC_ANGLAS_OLED_I2C_H_ */