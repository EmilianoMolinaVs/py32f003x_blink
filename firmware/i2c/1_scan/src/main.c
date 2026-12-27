#include "py32f0xx_hal.h"
#include <string.h>

// ==== Definición de pines I2C por software ====
#define I2C_SDA_PORT    GPIOA
#define I2C_SDA_PIN     GPIO_PIN_13
#define I2C_SCL_PORT    GPIOA
#define I2C_SCL_PIN     GPIO_PIN_14

// ==== Variables Globales ====
UART_HandleTypeDef huart1;

// ==== Prototipos de Funciones ====
void APP_SystemClockConfig(void);
void MX_UART1_Init(void);
void SoftI2C_Init(void);
void I2C_Scan(void);

static void UART_Print(const char *str);
static void UART_PrintHex8(uint8_t val);
static void UART_PrintDec(uint8_t val);
static void I2C_Delay(void);
static void SoftI2C_Start(void);
static void SoftI2C_Stop(void);
static uint8_t SoftI2C_WriteByte(uint8_t byte);

int main(void)
{
    HAL_Init();
    APP_SystemClockConfig();
    MX_UART1_Init();

    UART_Print("\r\n=== Escaner I2C PY32F003 (PA13=SDA, PA14=SCL) ===\r\n");
    UART_Print("Ventana SWD activa (3s) antes de tomar PA13/PA14...\r\n");

    // Retardo de seguridad: permite reconectar pyOCD tras un reset antes de deshabilitar SWD
    HAL_Delay(3000);

    SoftI2C_Init();

    while (1)
    {
        I2C_Scan();
        HAL_Delay(2000);
    }
}

// ==== ESCÁNER I2C ====
void I2C_Scan(void)
{
    uint8_t encontrados = 0;

    UART_Print("\r\nEscaneando bus I2C (0x08 - 0x77)...\r\n");

    // Verificar que las líneas estén en ALTO en reposo (pull-ups presentes y SWD desconectado)
    if (HAL_GPIO_ReadPin(I2C_SDA_PORT, I2C_SDA_PIN) == GPIO_PIN_RESET ||
        HAL_GPIO_ReadPin(I2C_SCL_PORT, I2C_SCL_PIN) == GPIO_PIN_RESET)
    {
        UART_Print("[ERROR] SDA o SCL atascados en BAJO. Revisa pull-ups o desconecta el programador SWD.\r\n");
        return;
    }

    // Rango estándar de direcciones I2C de 7 bits no reservadas
    for (uint8_t addr = 0x08; addr <= 0x77; addr++)
    {
        SoftI2C_Start();
        uint8_t ack = SoftI2C_WriteByte((uint8_t)(addr << 1)); // Bit R/W = 0 (escritura)
        SoftI2C_Stop();

        if (ack)
        {
            UART_Print("  -> Dispositivo encontrado en: ");
            UART_PrintHex8(addr);
            UART_Print("\r\n");
            encontrados++;
        }
    }

    if (encontrados == 0)
    {
        UART_Print("No se encontraron dispositivos I2C.\r\n");
    }
    else
    {
        UART_Print("Total encontrados: ");
        UART_PrintDec(encontrados);
        UART_Print("\r\n");
    }
}

// ==== DRIVER I2C POR SOFTWARE (BIT-BANGING ~70 kHz a 24 MHz) ====
void SoftI2C_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();

    // Poner pines en ALTO antes de configurarlos para evitar pulsos falsos en el bus
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET);

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin   = I2C_SDA_PIN | I2C_SCL_PIN;
    GPIO_InitStruct.Mode  = GPIO_MODE_OUTPUT_OD; // Drenador abierto obligatorio para I2C
    GPIO_InitStruct.Pull  = GPIO_PULLUP;         // Pull-up interno (se recomiendan 4.7k externas)
    GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);
}

static void I2C_Delay(void)
{
    // Aproximadamente 6-8 us a 24 MHz (~60-80 kHz de reloj I2C)
    for (volatile uint32_t i = 0; i < 40; i++)
    {
        __NOP();
    }
}

static void SoftI2C_Start(void)
{
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
    I2C_Delay();
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_RESET);
    I2C_Delay();
    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
    I2C_Delay();
}

static void SoftI2C_Stop(void)
{
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_RESET);
    I2C_Delay();
    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
    I2C_Delay();
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
    I2C_Delay();
}

static uint8_t SoftI2C_WriteByte(uint8_t byte)
{
    for (uint8_t i = 0; i < 8; i++)
    {
        if (byte & 0x80)
            HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
        else
            HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_RESET);

        byte <<= 1;
        I2C_Delay();
        HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
        I2C_Delay();
        HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
        I2C_Delay();
    }

    // Liberar SDA (alta impedancia en Open-Drain) para que el esclavo responda ACK
    HAL_GPIO_WritePin(I2C_SDA_PORT, I2C_SDA_PIN, GPIO_PIN_SET);
    I2C_Delay();
    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_SET);
    I2C_Delay();

    // ACK = nivel BAJO (0); NACK = nivel ALTO (1)
    uint8_t ack = (HAL_GPIO_ReadPin(I2C_SDA_PORT, I2C_SDA_PIN) == GPIO_PIN_RESET) ? 1 : 0;

    HAL_GPIO_WritePin(I2C_SCL_PORT, I2C_SCL_PIN, GPIO_PIN_RESET);
    I2C_Delay();

    return ack;
}

// ==== UTILIDADES UART ====
static void UART_Print(const char *str)
{
    HAL_UART_Transmit(&huart1, (uint8_t *)str, strlen(str), HAL_MAX_DELAY);
}

static void UART_PrintHex8(uint8_t val)
{
    const char hex[] = "0123456789ABCDEF";
    char buf[5];
    buf[0] = '0';
    buf[1] = 'x';
    buf[2] = hex[(val >> 4) & 0x0F];
    buf[3] = hex[val & 0x0F];
    buf[4] = '\0';
    UART_Print(buf);
}

static void UART_PrintDec(uint8_t val)
{
    char buf[4];
    uint8_t idx = 0;

    if (val >= 100)
    {
        buf[idx++] = '0' + (val / 100);
        val %= 100;
        buf[idx++] = '0' + (val / 10);
        val %= 10;
    }
    else if (val >= 10)
    {
        buf[idx++] = '0' + (val / 10);
        val %= 10;
    }
    buf[idx++] = '0' + val;
    buf[idx] = '\0';

    UART_Print(buf);
}

// ==== CONFIGURACIÓN UART Y RELOJ (TU BASE ORIGINAL) ====
void MX_UART1_Init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_USART2_CLK_ENABLE();

    GPIO_InitTypeDef GPIO_InitStruct = {0};
    GPIO_InitStruct.Pin       = GPIO_PIN_0 | GPIO_PIN_1;
    GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
    GPIO_InitStruct.Pull      = GPIO_PULLUP;
    GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_HIGH;
    GPIO_InitStruct.Alternate = GPIO_AF9_USART2;
    HAL_GPIO_Init(GPIOA, &GPIO_InitStruct);

    huart1.Instance          = USART2;
    huart1.Init.BaudRate     = 115200;
    huart1.Init.WordLength   = UART_WORDLENGTH_8B;
    huart1.Init.StopBits     = UART_STOPBITS_1;
    huart1.Init.Parity       = UART_PARITY_NONE;
    huart1.Init.Mode         = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl    = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    HAL_UART_Init(&huart1);
}

void APP_SystemClockConfig(void)
{
    RCC_OscInitTypeDef RCC_OscInitStruct = {0};
    RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

    RCC_OscInitStruct.OscillatorType      = RCC_OSCILLATORTYPE_HSI;
    RCC_OscInitStruct.HSIState            = RCC_HSI_ON;
    RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_24MHz;
    RCC_OscInitStruct.HSIDiv              = RCC_HSI_DIV1;
    HAL_RCC_OscConfig(&RCC_OscInitStruct);

    RCC_ClkInitStruct.ClockType      = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1;
    RCC_ClkInitStruct.SYSCLKSource   = RCC_SYSCLKSOURCE_HSI;
    RCC_ClkInitStruct.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV1;
    HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_0);
}

void SysTick_Handler(void)
{
    HAL_IncTick();
}