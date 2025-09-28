#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_system.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_heap_caps.h"
// #include "../lvgl__lvgl/src/font/lv_font_montserrat_24.c"
#include "lvgl.h"

static const char* TAG = "ili9488";

// Definiciones de pines - ajusta según tu conexión
#define TFT_MISO   19
#define TFT_MOSI   23
#define TFT_SCLK   18
#define TFT_CS     15
#define TFT_DC     2
#define TFT_RST    4

// Resolución ILI9488
#define TFT_WIDTH  320
#define TFT_HEIGHT 480

// colores 
#define COLOR_RED       0xF800
#define COLOR_GREEN     0x07E0
#define COLOR_BLUE      0x001F
#define COLOR_WHITE     0xFFFF
#define COLOR_BLACK     0x0000
#define COLOR_YELLOW    0xFFE0
#define COLOR_CYAN      0x07FF
#define COLOR_MAGENTA   0xF81F

static spi_device_handle_t spi;

// Comandos ILI9488
#define ILI9488_CASET  0x2A
#define ILI9488_PASET  0x2B
#define ILI9488_RAMWR  0x2C
// definicion de rotacion de la pantalla

#define ILI9488_rotation_madctil 0x36
// para 0 grados
#define TFT_MAD_MX  0x40
#define TFT_MAD_BGR 0x08
#define TFT_MAD_MY  0x80
#define TFT_MAD_MV  0x20
#define TFT_MAD_ML  0x10

// buffer para el LVGL

#define DRAW_BUF_SIZE (TFT_WIDTH * TFT_HEIGHT / 10 * (LV_COLOR_DEPTH / 8))
uint32_t draw_buf[DRAW_BUF_SIZE / 4];


// Función para enviar comando
void ili9488_send_cmd(const uint8_t cmd)
{
    esp_err_t ret;
    spi_transaction_t t;
    memset(&t, 0, sizeof(t));
    t.length = 8;
    t.tx_buffer = &cmd;
    gpio_set_level(TFT_DC, 0); // Comando
    ret = spi_device_polling_transmit(spi, &t);
    assert(ret == ESP_OK);
}

// Función para enviar datos
void ili9488_send_data(const uint8_t* data, int len)
{
    esp_err_t ret;
    spi_transaction_t t;

    if (len == 0) return;
    
    memset(&t, 0, sizeof(t));
    t.length = len * 8;
    t.tx_buffer = data;
    gpio_set_level(TFT_DC, 1); // Datos

    ret = spi_device_polling_transmit(spi, &t);
    assert(ret == ESP_OK);
}

// Función para enviar un byte de datos
void ili9488_send_data_byte(uint8_t data)
{
    ili9488_send_data(&data, 1);
}






void set_rotation(void){
    ili9488_send_cmd(ILI9488_rotation_madctil);
    // // 0 grados
    // // poner DC en 1
    ili9488_send_data_byte(TFT_MAD_MY | TFT_MAD_BGR);
}

// Inicialización del ILI9488
void ili9488_init_hardware(void)
{
    esp_err_t ret;

    // Configuración del bus SPI
    spi_bus_config_t buscfg = {
        .miso_io_num = TFT_MISO,
        .mosi_io_num = TFT_MOSI,
        .sclk_io_num = TFT_SCLK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = TFT_WIDTH * TFT_HEIGHT * 3
    };

    // Configuración del dispositivo SPI
    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = 26 * 1000 * 1000, // 26 MHz
        .mode = 0,
        .spics_io_num = TFT_CS,
        .queue_size = 7,
    };

    // Inicializar bus SPI
    ret = spi_bus_initialize(SPI2_HOST, &buscfg, SPI_DMA_CH_AUTO);
    ESP_ERROR_CHECK(ret);

    // Agregar dispositivo
    ret = spi_bus_add_device(SPI2_HOST, &devcfg, &spi);
    ESP_ERROR_CHECK(ret);

    // Configurar pines GPIO
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_DISABLE;
    io_conf.mode = GPIO_MODE_OUTPUT;
    io_conf.pin_bit_mask = (1ULL << TFT_DC) | (1ULL << TFT_RST);
    io_conf.pull_down_en = 0;
    io_conf.pull_up_en = 0;
    gpio_config(&io_conf);

    // Reset de la pantalla
    gpio_set_level(TFT_RST, 0);
    vTaskDelay(100 / portTICK_PERIOD_MS);
    gpio_set_level(TFT_RST, 1);
    vTaskDelay(100 / portTICK_PERIOD_MS);

    ESP_LOGI(TAG, "Inicializando ILI9488...");

    // Secuencia de inicialización ILI9488
    ili9488_send_cmd(0xE0); // Positive Gamma Control
    uint8_t gamma_p[] = {0x00, 0x03, 0x09, 0x08, 0x16, 0x0A, 0x3F, 0x78, 0x4C, 0x09, 0x0A, 0x08, 0x16, 0x1A, 0x0F};
    ili9488_send_data(gamma_p, sizeof(gamma_p));

    ili9488_send_cmd(0xE1); // Negative Gamma Control
    uint8_t gamma_n[] = {0x00, 0x16, 0x19, 0x03, 0x0F, 0x05, 0x32, 0x45, 0x46, 0x04, 0x0E, 0x0D, 0x35, 0x37, 0x0F};
    ili9488_send_data(gamma_n, sizeof(gamma_n));

    ili9488_send_cmd(0xC0); // Power Control 1
    uint8_t pwr1[] = {0x17, 0x15};
    ili9488_send_data(pwr1, sizeof(pwr1));

    ili9488_send_cmd(0xC1); // Power Control 2
    ili9488_send_data_byte(0x41);

    ili9488_send_cmd(0xC5); // VCOM Control
    uint8_t vcom[] = {0x00, 0x12, 0x80};
    ili9488_send_data(vcom, sizeof(vcom));

    ili9488_send_cmd(0x36); // Memory Access Control
    ili9488_send_data_byte(0x48); // Rotación y orientación

    ili9488_send_cmd(0x3A); // Pixel Format Set
    ili9488_send_data_byte(0x66); // 18-bit color

    ili9488_send_cmd(0xB0); // Interface Mode Control
    ili9488_send_data_byte(0x80);

    ili9488_send_cmd(0xB1); // Frame Rate Control
    ili9488_send_data_byte(0xA0);

    ili9488_send_cmd(0xB4); // Display Inversion Control
    ili9488_send_data_byte(0x02);

    ili9488_send_cmd(0xB6); // Display Function Control
    uint8_t dfc[] = {0x02, 0x02, 0x3B};
    ili9488_send_data(dfc, sizeof(dfc));

    // ili9488_send_cmd(0xE9); // Set Image Function
    // ili9488_send_data_byte(0x00);
    
    ili9488_send_cmd(0xB7); // Entry mode set
    ili9488_send_data_byte(0x06);

    ili9488_send_cmd(0xF7); // Adjust Control 3
    uint8_t adj[] = {0xA9, 0x51, 0x2C, 0x82};
    ili9488_send_data(adj, sizeof(adj));

    ili9488_send_cmd(0x11); // Sleep Out
    vTaskDelay(120 / portTICK_PERIOD_MS);
    
    ili9488_send_cmd(0x29); // Display On
    vTaskDelay(25 / portTICK_PERIOD_MS);
    
    // definir rotacion de la pantalla

    set_rotation();

    ESP_LOGI(TAG, "ILI9488 inicializado correctamente");
}

// Función para establecer ventana de dibujo
void ili9488_set_addr_window(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1)
{
    ili9488_send_cmd(ILI9488_CASET); // Column Address Set
    ili9488_send_data_byte(x0 >> 8);
    ili9488_send_data_byte(x0 & 0xFF);
    ili9488_send_data_byte(x1 >> 8);
    ili9488_send_data_byte(x1 & 0xFF);

    ili9488_send_cmd(ILI9488_PASET); // Page Address Set
    ili9488_send_data_byte(y0 >> 8);
    ili9488_send_data_byte(y0 & 0xFF);
    ili9488_send_data_byte(y1 >> 8);
    ili9488_send_data_byte(y1 & 0xFF);

    ili9488_send_cmd(ILI9488_RAMWR); // Memory Write
}

// Función para convertir RGB565 a RGB666
void rgb565_to_rgb666(uint16_t color, uint8_t* rgb666)
{
    uint8_t r = (color >> 11) & 0x1F;
    uint8_t g = (color >> 5) & 0x3F;
    uint8_t b = color & 0x1F;

    rgb666[0] = (r << 3) | (r >> 2); // Red
    rgb666[1] = (g << 2) | (g >> 4); // Green
    rgb666[2] = (b << 3) | (b >> 2); // Blue
}

// Función para dibujar un píxel individual
void draw_pixel(uint16_t x, uint16_t y, uint16_t color)
{
    if (x >= TFT_WIDTH || y >= TFT_HEIGHT) return;
    
    // Establecer ventana para un solo píxel
    ili9488_set_addr_window(x, y, x, y);
    
    // Convertir color RGB565 a RGB666
    uint8_t rgb666[3];
    rgb565_to_rgb666((uint16_t)color, rgb666);
    
    // Enviar datos del color
    ili9488_send_data(rgb666, 3);
}

void set_px(uint16_t color){
    
    // Convertir color RGB565 a RGB666
    uint8_t rgb666[3];
    rgb565_to_rgb666((uint16_t)color, rgb666);
    
    // Enviar datos del color
    ili9488_send_data(rgb666, 3);
}

// Función para llenar un rectángulo
void fill_rect(uint16_t x, uint16_t y, uint32_t w, uint32_t h, uint16_t color)
{
    if (x >= TFT_WIDTH || y >= TFT_HEIGHT) return;
    
    // Ajustar límites
    if (x + w > TFT_WIDTH) w = TFT_WIDTH - x;
    if (y + h > TFT_HEIGHT) h = TFT_HEIGHT - y;
    
    // Establecer ventana
    ili9488_set_addr_window(x, y, x + w - 1, y + h - 1);
    
    // Convertir color RGB565 a RGB666
    uint8_t rgb666[3];
    rgb565_to_rgb666(color, rgb666);
    
    // Calcular total de píxeles
    uint32_t total_pixels = w * h;
    
    // Para optimizar, enviamos bloques de píxeles
    uint8_t* pixel_buffer = heap_caps_malloc(3 * 1024, MALLOC_CAP_DMA); // Buffer de 1KB píxeles
    size_t free_dma = heap_caps_get_free_size(MALLOC_CAP_DMA);
    ESP_LOGI("DMA","Memoria libre para DMA: %d bytes\n", free_dma);
    if (pixel_buffer) {
        // Llenar buffer con el color
        for (int i = 0; i < 1024; i++) {
            pixel_buffer[i * 3] = rgb666[0];
            pixel_buffer[i * 3 + 1] = rgb666[1];
            pixel_buffer[i * 3 + 2] = rgb666[2];
        }
        
        // Enviar píxeles en bloques
        uint32_t pixels_sent = 0;
        while (pixels_sent < total_pixels) {
            uint32_t pixels_to_send = (total_pixels - pixels_sent) > 1024 ? 1024 : (total_pixels - pixels_sent);
            ili9488_send_data(pixel_buffer, pixels_to_send * 3);
            pixels_sent += pixels_to_send;
        }
        
        free(pixel_buffer);
    } else {
        // Si no hay memoria para buffer, enviar píxel por píxel
        for (uint32_t i = 0; i < total_pixels; i++) {
            ili9488_send_data(rgb666, 3);
        }
    }
}

// Función para llenar toda la pantalla
void fill_screen(uint16_t color)
{
    fill_rect(0, 0, TFT_WIDTH, TFT_HEIGHT, color);
}

// Función para dibujar línea horizontal
void draw_hline(uint16_t x, uint16_t y, uint16_t w, uint16_t color)
{
    fill_rect(x, y, w, 1, color);
}

// Función para dibujar línea vertical
void draw_vline(uint16_t x, uint16_t y, uint16_t h, uint16_t color)
{
    fill_rect(x, y, 1, h, color);
}

// Función para dibujar rectángulo (solo borde)
void draw_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t color)
{
    draw_hline(x, y, w, color);                    // Línea superior
    draw_hline(x, y + h - 1, w, color);           // Línea inferior
    draw_vline(x, y, h, color);                   // Línea izquierda
    draw_vline(x + w - 1, y, h, color);           // Línea derecha
}

// Función para dibujar línea (algoritmo de Bresenham)
void draw_line(int x0, int y0, int x1, int y1, uint16_t color)
{
    int dx = abs(x1 - x0);
    int dy = abs(y1 - y0);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    
    while (1) {
        draw_pixel(x0, y0, color);
        
        if (x0 == x1 && y0 == y1) break;
        
        int e2 = 2 * err;
        if (e2 > -dy) {
            err -= dy;
            x0 += sx;
        }
        if (e2 < dx) {
            err += dx;
            y0 += sy;
        }
    }
}

// Función de prueba para mostrar diferentes formas
void test_display(void)
{
    ESP_LOGI(TAG, "Iniciando prueba de display");
    
    // Llenar pantalla de negro
    fill_screen(COLOR_BLACK);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    
    // Llenar pantalla de colores básicos
    fill_screen(COLOR_RED);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    
    fill_screen(COLOR_GREEN);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    
    fill_screen(COLOR_BLUE);
    vTaskDelay(1000 / portTICK_PERIOD_MS);
    
    // Pantalla negra de base
    fill_screen(COLOR_BLACK);
    
    // Dibujar rectángulos de colores
    fill_rect(10, 10, 100, 80, COLOR_RED);
    fill_rect(120, 10, 100, 80, COLOR_GREEN);
    fill_rect(230, 10, 80, 80, COLOR_BLUE);
    
    fill_rect(10, 100, 100, 80, COLOR_CYAN);
    fill_rect(120, 100, 100, 80, COLOR_MAGENTA);
    fill_rect(230, 100, 80, 80, COLOR_YELLOW);
    
    // Dibujar algunos rectángulos con borde
    draw_rect(50, 200, 100, 60, COLOR_WHITE);
    draw_rect(170, 200, 100, 60, COLOR_WHITE);
    
    // Dibujar líneas
    draw_line(10, 300, 310, 300, COLOR_WHITE);
    draw_line(160, 280, 160, 470, COLOR_WHITE);
    draw_line(10, 320, 310, 470, COLOR_RED);
    draw_line(310, 320, 10, 470, COLOR_GREEN);
    
    // Dibujar píxeles individuales formando un patrón
    for (int i = 0; i < 100; i++) {
        draw_pixel(50 + i, 350 + (i % 20), COLOR_YELLOW);
        draw_pixel(50 + i, 370 - (i % 20), COLOR_CYAN);
    }
    
    ESP_LOGI(TAG, "Prueba completada");
}



void my_disp_flush(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map){

    uint32_t w = (area->x2 - area->x1 + 1);
    uint32_t h = (area->y2 - area->y1 + 1);
    uint32_t total_pixels = w * h; // 15360 pixeles

    ili9488_set_addr_window(area->x1, area->y1, area->x2, area->y2);

    
    gpio_set_level(TFT_DC, 1); // Datos
    for(int i = 0; i < total_pixels; i++){
    uint16_t color = ((uint16_t*)px_map)[i];
    uint8_t buf[3];

    // Convertimos RGB565 -> RGB666
    buf[0] = (color & 0xF800) >> 8;   // rojo 5 bits -> 8 bits (aprox)
    buf[1] = (color & 0x07E0) >> 3;   // verde 6 bits -> 8 bits
    buf[2] = (color & 0x001F) << 3;   // azul 5 bits -> 8 bits

    spi_transaction_t t;
    memset(&t, 0, sizeof(t));

    t.length = 3 * 8;      // 3 bytes = 24 bits
    t.tx_buffer = buf;

    esp_err_t ret = spi_device_polling_transmit(spi, &t);
    assert(ret == ESP_OK);
}
    gpio_set_level(TFT_DC, 0); // Datos

    lv_display_flush_ready(disp);

}

uint32_t millis_espidf(void) {
    // esp_timer_get_time() devuelve microsegundos, dividimos entre 1000
    return (uint32_t)(lv_timer_get_idle() / 1000ULL);
}

void init_lvgl(){
    lv_init();

    lv_tick_set_cb(millis_espidf);

    lv_display_t * disp = lv_display_create(TFT_WIDTH,TFT_HEIGHT);
    lv_display_set_flush_cb(disp, my_disp_flush);
    lv_display_set_buffers(disp, draw_buf, NULL, sizeof(draw_buf), LV_DISPLAY_RENDER_MODE_PARTIAL);
    
    lv_display_set_rotation(disp, LV_DISP_ROTATION_0);

    /* Crear un objeto pantalla */
    lv_obj_t *scr = lv_screen_active();

    /* Cambiar color de fondo a negro */
    lv_obj_set_style_bg_color(scr, lv_color_black(), 0);

    /* Crear un label */
    lv_obj_t *label = lv_label_create(scr);
        lv_obj_set_width(label, LV_SIZE_CONTENT);   /// 1
    lv_obj_set_height(label, LV_SIZE_CONTENT);
    lv_label_set_text(label, "Hola LVGL 9.1!");

    /* Poner texto en blanco */
    lv_obj_set_style_text_color(label, lv_color_white(), 0);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_24, LV_PART_MAIN | LV_STATE_DEFAULT);


    /* Centrar el label en la pantalla */
    // lv_obj_center(label);
    
}

// Función principal
void app_main(void)
{
    ESP_LOGI(TAG, "Iniciando demo ILI9488");
    
    // Inicializar hardware del display
    ili9488_init_hardware();
    // fill_screen(COLOR_BLACK);

    size_t free_dma = heap_caps_get_free_size(MALLOC_CAP_DMA);
    ESP_LOGI("DMA","Memoria libre para DMA: %d bytes\n", free_dma);
    
    // Ejecutar prueba
    // test_display();

    init_lvgl();

    printf("LVGL VERSION %d.%d.%d", lv_version_major(), lv_version_minor(), lv_version_patch());
    
    ESP_LOGI(TAG, "Sistema iniciado. La pantalla debería mostrar la interfaz de prueba.");
    
    // Tarea principal - aquí puedes agregar tu lógica de aplicación
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10));
        lv_timer_handler();
    }
}