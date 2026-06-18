#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>

#define DEVICE_PATH "/dev/strezikozin-driver"

int main(void) {
  int fd = open(DEVICE_PATH, O_RDONLY);
  if (fd < 0) {
    perror("Failed to open " DEVICE_PATH);
    return 1;
  }

  printf("Reading from %s cdev:\n", DEVICE_PATH);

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
