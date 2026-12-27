/*
Borrar:
pyocd erase -t py32f003x4 --chip --connect under-reset --config ./Misc/pyocd.yaml

Se debe mandar el GPIO PB0 RESET a GND y soltar al momento de 
ejecutar el comando make flash, dado que el bus de programación se queda
flotado por el de I2C. 
*/ 


#include "py32f0xx_hal.h"
#include <string.h>
#include <stdint.h>

// Dirección I2C de 7 bits desplazada 1 bit a la izquierda (cambia 0x3C por 0x3D si tu escáner mostró 0x3D)
#define SSD1306_ADDR (0x3C << 1)
#define SSD1306_CTRL_CMD 0x00
#define SSD1306_CTRL_DATA 0x40

UART_HandleTypeDef huart1;
I2C_HandleTypeDef hi2c;

// ==== Prototipos ====
void APP_SystemClockConfig(void);
void MX_UART1_Init(void);
void MX_I2C_Init(void);

static void UART_Print(const char *str);
static void SSD1306_WriteCmd(uint8_t cmd);
static uint8_t SSD1306_Init(void);
static void SSD1306_SetCursor(uint8_t page, uint8_t col);
static void SSD1306_Clear(void);
static void SSD1306_WriteChar(char c);
static void SSD1306_WriteString(uint8_t page, uint8_t col, const char *str);

// ==== Fuente mínima 5x7 (cada byte es una columna vertical, bit 0 arriba) ====
typedef struct
{
    char ch;
    uint8_t cols[5];
} Glyph5x7;

static const Glyph5x7 FONT_5X7[] = {
    {' ', {0x00, 0x00, 0x00, 0x00, 0x00}},
    {'!', {0x00, 0x00, 0x5F, 0x00, 0x00}},
    {'%', {0x43, 0x33, 0x08, 0x66, 0x61}},
    {'(', {0x00, 0x1C, 0x22, 0x41, 0x00}},
    {')', {0x00, 0x41, 0x22, 0x1C, 0x00}},
    {'+', {0x08, 0x08, 0x3E, 0x08, 0x08}},
    {',', {0x00, 0x40, 0x30, 0x00, 0x00}},
    {'-', {0x08, 0x08, 0x08, 0x08, 0x08}},
    {'.', {0x00, 0x60, 0x60, 0x00, 0x00}},
    {'/', {0x40, 0x30, 0x08, 0x06, 0x01}},
    {':', {0x00, 0x36, 0x36, 0x00, 0x00}},
    {'=', {0x14, 0x14, 0x14, 0x14, 0x14}},
    {'?', {0x02, 0x01, 0x59, 0x05, 0x02}},
    {'0', {0x3E, 0x41, 0x49, 0x41, 0x3E}},
    {'1', {0x00, 0x42, 0x7F, 0x40, 0x00}},
    {'2', {0x72, 0x49, 0x49, 0x49, 0x46}},
    {'3', {0x22, 0x41, 0x49, 0x49, 0x36}},
    {'4', {0x0F, 0x08, 0x08, 0x7F, 0x08}},
    {'5', {0x2F, 0x49, 0x49, 0x49, 0x31}},
    {'6', {0x3E, 0x49, 0x49, 0x49, 0x32}},
    {'7', {0x01, 0x61, 0x19, 0x05, 0x03}},
    {'8', {0x36, 0x49, 0x49, 0x49, 0x36}},
    {'9', {0x26, 0x49, 0x49, 0x49, 0x3E}},
    {'A', {0x7E, 0x09, 0x09, 0x09, 0x7E}},
    {'B', {0x7F, 0x49, 0x49, 0x49, 0x36}},
    {'C', {0x3E, 0x41, 0x41, 0x41, 0x22}},
    {'D', {0x7F, 0x41, 0x41, 0x41, 0x3E}},
    {'E', {0x7F, 0x49, 0x49, 0x49, 0x41}},
    {'F', {0x7F, 0x09, 0x09, 0x09, 0x01}},
    {'G', {0x3E, 0x41, 0x49, 0x49, 0x3A}},
    {'H', {0x7F, 0x08, 0x08, 0x08, 0x7F}},
    {'I', {0x41, 0x41, 0x7F, 0x41, 0x41}},
    {'J', {0x20, 0x40, 0x41, 0x3F, 0x01}},
    {'K', {0x7F, 0x08, 0x14, 0x22, 0x41}},
    {'L', {0x7F, 0x40, 0x40, 0x40, 0x40}},
    {'M', {0x7F, 0x02, 0x0C, 0x02, 0x7F}},
    {'N', {0x7F, 0x04, 0x08, 0x10, 0x7F}},
    {'O', {0x3E, 0x41, 0x41, 0x41, 0x3E}},
    {'P', {0x7F, 0x09, 0x09, 0x09, 0x06}},
    {'Q', {0x3E, 0x41, 0x51, 0x21, 0x5E}},
    {'R', {0x7F, 0x09, 0x19, 0x29, 0x46}},
    {'S', {0x26, 0x49, 0x49, 0x49, 0x32}},
    {'T', {0x01, 0x01, 0x7F, 0x01, 0x01}},
    {'U', {0x3F, 0x40, 0x40, 0x40, 0x3F}},
    {'V', {0x1F, 0x20, 0x40, 0x20, 0x1F}},
    {'W', {0x3F, 0x40, 0x38, 0x40, 0x3F}},
    {'X', {0x63, 0x14, 0x08, 0x14, 0x63}},
    {'Y', {0x07, 0x08, 0x70, 0x08, 0x07}},
    {'Z', {0x61, 0x51, 0x49, 0x45, 0x43}},
};

int main(void)
{
    HAL_Init();
    APP_SystemClockConfig();
    MX_UART1_Init();

    UART_Print("\r\n=== OLED SSD1306 PY32F003 ===\r\n");
    UART_Print("Ventana SWD activa (3s)...\r\n");
    HAL_Delay(3000);

    MX_I2C_Init();

    if (SSD1306_Init())
    {
        UART_Print("SSD1306 inicializada correctamente.\r\n");
        SSD1306_Clear();

        // Pantalla 128x64 dividida en 8 páginas verticales (0 a 7) y 128 columnas (0 a 127)
        SSD1306_WriteString(2, 30, "Hola mi amor");
        SSD1306_WriteString(4, 20, "Te amo mucho <3");
    }
    else
    {
        UART_Print("[ERROR] No se detecto la SSD1306 en esa direccion I2C.\r\n");
    }

    while (1)
    {
        HAL_Delay(1000);
    }
}

// ==== DRIVER SSD1306 DIRECTO POR PÁGINAS ====
static void SSD1306_WriteCmd(uint8_t cmd)
{
    uint8_t packet[2] = {SSD1306_CTRL_CMD, cmd};
    HAL_I2C_Master_Transmit(&hi2c, SSD1306_ADDR, packet, 2, 100);
}

static uint8_t SSD1306_Init(void)
{
    if (HAL_I2C_IsDeviceReady(&hi2c, SSD1306_ADDR, 3, 50) != HAL_OK)
    {
        return 0;
    }

    HAL_Delay(50); // Esperar estabilización interna de la pantalla

    const uint8_t init_cmds[] = {
        0xAE,       // Apagar pantalla durante configuración
        0x20, 0x02, // Modo de direccionamiento por páginas
        0xB0,       // Página inicial 0
        0xC8,       // Escaneo vertical invertido (orientación normal)
        0x00,       // Columna baja = 0
        0x10,       // Columna alta = 0
        0x40,       // Línea de inicio = 0
        0x81, 0x7F, // Contraste medio-alto
        0xA1,       // Remapeo horizontal (columna 127 -> SEG0)
        0xA6,       // Pantalla normal (no invertida)
        0xA8, 0x3F, // Multiplexado 1/64 (para 128x64)
        0xA4,       // Mostrar contenido de la RAM
        0xD3, 0x00, // Desplazamiento vertical = 0
        0xD5, 0x80, // Frecuencia de reloj del oscilador
        0xD9, 0x22, // Periodo de precarga
        0xDA, 0x12, // Configuración de pines COM para 128x64
        0xDB, 0x20, // Nivel de voltaje VCOMH
        0x8D, 0x14, // Habilitar bomba de carga interna (obligatorio)
        0xAF        // Encender pantalla
    };

    for (uint8_t i = 0; i < sizeof(init_cmds); i++)
    {
        SSD1306_WriteCmd(init_cmds[i]);
    }

    return 1;
}

static void SSD1306_SetCursor(uint8_t page, uint8_t col)
{
    SSD1306_WriteCmd(0xB0 | (page & 0x07));
    SSD1306_WriteCmd(0x00 | (col & 0x0F));
    SSD1306_WriteCmd(0x10 | ((col >> 4) & 0x0F));
}

static void SSD1306_Clear(void)
{
    // 1 byte de control (0x40) + 16 columnas vacías (8 bloques x 16 = 128 columnas)
    uint8_t blank[17];
    memset(blank, 0x00, sizeof(blank));
    blank[0] = SSD1306_CTRL_DATA;

    for (uint8_t page = 0; page < 8; page++)
    {
        SSD1306_SetCursor(page, 0);
        for (uint8_t block = 0; block < 8; block++)
        {
            HAL_I2C_Master_Transmit(&hi2c, SSD1306_ADDR, blank, sizeof(blank), 100);
        }
    }
}

static void SSD1306_WriteChar(char c)
{
    // Convertir minúsculas (a-z) a mayúsculas (A-Z)
    if (c >= 'a' && c <= 'z')
    {
        c = (char)(c - 32);
    }

    uint8_t packet[7] = {SSD1306_CTRL_DATA, 0, 0, 0, 0, 0, 0};
    uint8_t count = sizeof(FONT_5X7) / sizeof(FONT_5X7[0]);

    for (uint8_t i = 0; i < count; i++)
    {
        if (FONT_5X7[i].ch == c)
        {
            memcpy(&packet[1], FONT_5X7[i].cols, 5);
            break;
        }
    }

    HAL_I2C_Master_Transmit(&hi2c, SSD1306_ADDR, packet, sizeof(packet), 100);
}

static void SSD1306_WriteString(uint8_t page, uint8_t col, const char *str)
{
    uint8_t cur_page = page;
    uint8_t cur_col = col;

    SSD1306_SetCursor(cur_page, cur_col);

    while (*str && cur_page < 8)
    {
        if (*str == '\n')
        {
            cur_page++;
            cur_col = 0;
            if (cur_page < 8)
            {
                SSD1306_SetCursor(cur_page, cur_col);
            }
            str++;
            continue;
        }

        // Si la siguiente letra no cabe antes de la columna 128, baja de renglón
        if (cur_col + 6 > 128)
        {
            cur_page++;
            cur_col = 0;
            if (cur_page >= 8)
            {
                break;
            }
            SSD1306_SetCursor(cur_page, cur_col);
        }

        SSD1306_WriteChar(*str++);
        cur_col += 6;
    }
}

// ==== CONFIGURACIÓN DE PERIFÉRICOS ====
void MX_I2C_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_GPIOB_CLK_ENABLE();
    __HAL_RCC_I2C_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};

    // Liberar PA13/PA14 en alta impedancia para no interferir con PA10/PB6
    GPIO_InitStruct.Pin = GPIO_PIN_13 | GPIO_PIN_14;
    GPIO_InitStruct.Mode = GPIO_MODE_ANALOG;
    GPIO_InitStruct.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    // PB6 = I2C_SCL (AF6)
    GPIO_InitStruct.Pin = GPIO_PIN_6;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF6_I2C;
    HAL_GPIO_Init(GPIOB, &GPIO_InitStruct);

    // PA10 = I2C_SDA (AF6)
    GPIO_InitStruct.Pin = GPIO_PIN_10;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_OD;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF6_I2C;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    hi2c.Instance = I2C;
    hi2c.Init.ClockSpeed = 100000;
    hi2c.Init.DutyCycle = I2C_DUTYCYCLE_2;
    hi2c.Init.OwnAddress1 = 0;
    hi2c.Init.GeneralCallMode = I2C_GENERALCALL_DISABLE;
    hi2c.Init.NoStretchMode = I2C_NOSTRETCH_DISABLE;
    HAL_I2C_Init(&hi2c);
}

static void UART_Print(const char *str)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)str, (uint16_t)strlen(str), HAL_MAX_DELAY);
}

void MX_UART1_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin = GPIO_PIN_0 | GPIO_PIN_1;
    GPIO_InitStruct.Mode = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull = GPIO_PULLUP;
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF9_USART2;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    huart1.Instance = USART2;
    huart1.Init.BaudRate = 115200;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart1);
}

void APP_SystemClockConfig(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_24MHz;
    RCC_OscInitStruct.HSIDiv = RCC_HSI_DIV1;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
    RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}