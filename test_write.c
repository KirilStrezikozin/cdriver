#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/strezikozin-driver"

int main(int argc, char *argv[]) {
  const char *message = argc > 1 ? argv[1] : "Hello from user!\n";

  int fd = open(DEVICE_PATH, O_RDWR);
  if (fd < 0) {
    perror("Failed to open " DEVICE_PATH);
    return 1;
  }

  ssize_t bytes_written = write(fd, message, strlen(message));
  if (bytes_written < 0) {
    perror("Error writing");
    close(fd);
    return 1;
  }
  printf("Wrote %zd bytes to %s\n", bytes_written, DEVICE_PATH);

  printf("Reading back from %s cdev:\n", DEVICE_PATH);

  char c;
  ssize_t bytes_read;
  while ((bytes_read = read(fd, &c, 1)) > 0) {
    printf("%c", c);
  }

  if (bytes_read < 0) {
    perror("Error reading");
    close(fd);
    return 1;
  }

  close(fd);
  return 0;
}
