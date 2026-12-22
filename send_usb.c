#include <libusb.h>
#include <stdio.h>
#include <stdlib.h>

enum {
    BROTHER_VENDOR_ID = 0x04f9,
    DCP_T300_PRODUCT_ID = 0x0393,
    PRINTER_SUBCLASS = 1,
    TRANSFER_TIMEOUT_MS = 8000,
};

static int find_printer_interface(libusb_device *device, int *number,
                                  unsigned char *endpoint)
{
    struct libusb_config_descriptor *config = NULL;
    int status = libusb_get_active_config_descriptor(device, &config);
    if (status < 0) {
        return status;
    }
    status = LIBUSB_ERROR_NOT_FOUND;
    for (int i = 0; i < config->bNumInterfaces; i++) {
        const struct libusb_interface *interface = &config->interface[i];
        for (int a = 0; a < interface->num_altsetting; a++) {
            const struct libusb_interface_descriptor *alt = &interface->altsetting[a];
            if (alt->bAlternateSetting != 0 ||
                alt->bInterfaceClass != LIBUSB_CLASS_PRINTER ||
                alt->bInterfaceSubClass != PRINTER_SUBCLASS) {
                continue;
            }
            for (int e = 0; e < alt->bNumEndpoints; e++) {
                const struct libusb_endpoint_descriptor *ep = &alt->endpoint[e];
                if ((ep->bEndpointAddress & LIBUSB_ENDPOINT_DIR_MASK) == LIBUSB_ENDPOINT_OUT &&
                    (ep->bmAttributes & LIBUSB_TRANSFER_TYPE_MASK) == LIBUSB_TRANSFER_TYPE_BULK) {
                    *number = alt->bInterfaceNumber;
                    *endpoint = ep->bEndpointAddress;
                    status = LIBUSB_SUCCESS;
                    goto done;
                }
            }
        }
    }
done:
    libusb_free_config_descriptor(config);
    return status;
}

static int send_job(libusb_device_handle *handle, unsigned char endpoint,
                    FILE *job, size_t *sent)
{
    unsigned char buffer[16384];
    size_t length;
    while ((length = fread(buffer, 1, sizeof(buffer), job)) != 0) {
        int transferred = 0;
        int status = libusb_bulk_transfer(handle, endpoint, buffer, (int)length,
                                           &transferred, TRANSFER_TIMEOUT_MS);
        *sent += transferred;
        if (status < 0) {
            return status;
        }
        if (transferred != (int)length) {
            return LIBUSB_ERROR_IO;
        }
    }
    return ferror(job) || !*sent ? LIBUSB_ERROR_IO : LIBUSB_SUCCESS;
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Usage: %s job.bin\n", argv[0]);
        return EXIT_FAILURE;
    }
    FILE *job = fopen(argv[1], "rb");
    if (!job) {
        perror("ERROR: Could not open print job");
        return EXIT_FAILURE;
    }

    libusb_context *context = NULL;
    libusb_device **devices = NULL;
    libusb_device_handle *handle = NULL;
    libusb_device *printer = NULL;
    size_t sent = 0;
    int interface = -1;
    unsigned char endpoint = 0;
    const char *operation = "initialize USB";
    int status = libusb_init(&context);
    if (status < 0) {
        goto done;
    }

    operation = "enumerate USB devices";
    ssize_t count = libusb_get_device_list(context, &devices);
    if (count < 0) {
        status = (int)count;
        goto done;
    }
    operation = "locate a single Brother DCP-T300";
    for (ssize_t i = 0; i < count; i++) {
        struct libusb_device_descriptor descriptor;
        if (libusb_get_device_descriptor(devices[i], &descriptor) != 0 ||
            descriptor.idVendor != BROTHER_VENDOR_ID ||
            descriptor.idProduct != DCP_T300_PRODUCT_ID) {
            continue;
        }
        if (printer) {
            status = LIBUSB_ERROR_BUSY;
            goto done;
        }
        printer = devices[i];
    }
    if (!printer) {
        status = LIBUSB_ERROR_NO_DEVICE;
        goto done;
    }
    operation = "find the USB printer interface";
    status = find_printer_interface(printer, &interface, &endpoint);
    if (status < 0) {
        goto done;
    }
    operation = "open the DCP-T300";
    status = libusb_open(printer, &handle);
    if (status < 0) {
        goto done;
    }
    operation = "claim the USB printer interface";
    status = libusb_claim_interface(handle, interface);
    if (status < 0) {
        goto done;
    }
    operation = "send the print job";
    status = send_job(handle, endpoint, job, &sent);
    libusb_release_interface(handle, interface);

done:
    if (status < 0) {
        fprintf(stderr, "ERROR: Could not %s: %s (%zu bytes sent)\n",
                operation, libusb_error_name(status), sent);
    } else {
        fprintf(stderr, "INFO: Sent %zu bytes to the Brother DCP-T300\n", sent);
    }
    if (handle) {
        libusb_close(handle);
    }
    if (devices) {
        libusb_free_device_list(devices, 1);
    }
    if (context) {
        libusb_exit(context);
    }
    fclose(job);
    return status < 0 ? EXIT_FAILURE : EXIT_SUCCESS;
}
