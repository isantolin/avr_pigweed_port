#include <avr/eeprom.h>
#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/sleep.h>
#include <stdint.h>

static void uart0_init(void) {
  const uint16_t ubrr = (uint16_t)((((F_CPU / 4UL) / 115200UL) - 1UL) / 2UL);
  UCSR0A = (uint8_t)((UCSR0A & (1U << UDRE0)) | (1U << U2X0) | (1U << TXC0));
  UBRR0H = (uint8_t)(ubrr >> 8);
  UBRR0L = (uint8_t)(ubrr & 0xffU);
  UCSR0C = (uint8_t)((1U << UCSZ01) | (1U << UCSZ00));
  UCSR0B = (uint8_t)((1U << RXEN0) | (1U << TXEN0));
}

static void uart1_init(void) {
  const uint16_t ubrr = (uint16_t)((((F_CPU / 4UL) / 115200UL) - 1UL) / 2UL);
  UCSR1A = (uint8_t)((UCSR1A & (1U << UDRE1)) | (1U << U2X1) | (1U << TXC1));
  UBRR1H = (uint8_t)(ubrr >> 8);
  UBRR1L = (uint8_t)(ubrr & 0xffU);
  UCSR1C = (uint8_t)((1U << UCSZ11) | (1U << UCSZ10));
  UCSR1B = (uint8_t)((1U << RXEN1) | (1U << TXEN1));
}

static void uart0_write_byte(uint8_t value) {
  while ((UCSR0A & (1U << UDRE0)) == 0U) {
  }
  UDR0 = value;
}

static void uart1_write_byte(uint8_t value) {
  while ((UCSR1A & (1U << UDRE1)) == 0U) {
  }
  UDR1 = value;
}

static void uart0_write(const char *message) {
  for (uint8_t i = 0; message[i] != '\0'; ++i) {
    uart0_write_byte((uint8_t)message[i]);
  }
  while ((UCSR0A & (1U << TXC0)) == 0U) {
  }
}

static void uart1_write(const char *message) {
  for (uint8_t i = 0; message[i] != '\0'; ++i) {
    uart1_write_byte((uint8_t)message[i]);
  }
  while ((UCSR1A & (1U << TXC1)) == 0U) {
  }
}

static void uart0_write_hex8(uint8_t value) {
  static const char digits[] = "0123456789ABCDEF";
  uart0_write_byte((uint8_t)digits[(value >> 4) & 0x0FU]);
  uart0_write_byte((uint8_t)digits[value & 0x0FU]);
}

int main(void) {
  uart0_init();
  uart1_init();
  sei();

  uart0_write("PW_EMU_UART_READY\r\n");
  uart0_write("PW_EMU_UART0_READY\r\n");
  uart1_write("PW_EMU_UART1_READY\r\n");

  uint8_t done0 = 0U;
  uint8_t done1 = 0U;
  while (!done0 || !done1) {
    if (!done0 && (UCSR0A & (1U << RXC0)) != 0U) {
      const uint8_t command = UDR0;
      if (command == 'G') {
        uart0_write("PW_EMU_UART_PASS\r\n");
        done0 = 1U;
      } else if (command == '0') {
        uart0_write("PW_EMU_UART0_PASS\r\n");
        done0 = 1U;
      } else if (command == 'P') {
        uart0_write("PINB=");
        uart0_write_hex8(PINB);
        uart0_write("\r\n");
      } else if (command == 'E') {
        const uint8_t ee0 = eeprom_read_byte((const uint8_t *)0);
        uart0_write("EE0=");
        uart0_write_hex8(ee0);
        uart0_write("\r\n");
      } else if (command == 'X') {
        // ATmega2560 has 0x20000 words of flash. Emit a long JMP directly:
        // a C function pointer may be truncated to 16 bits by the AVR ABI.
        // Word address 0x20000 is one past the final valid flash word.
        __asm__ volatile("jmp 0x20000" ::: "memory");
      } else {
        uart0_write("PW_EMU_UART_FAIL\r\n");
        done0 = 1U;
      }
    }
    if (!done1 && (UCSR1A & (1U << RXC1)) != 0U) {
      const uint8_t command = UDR1;
      if (command == '1') {
        uart1_write("PW_EMU_UART1_PASS\r\n");
      } else {
        uart1_write("PW_EMU_UART1_FAIL\r\n");
      }
      done1 = 1U;
    }
  }

  set_sleep_mode(SLEEP_MODE_IDLE);
  sleep_enable();
  for (;;) {
    sleep_cpu();
  }
}
