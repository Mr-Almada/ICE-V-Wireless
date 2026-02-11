idf_component_register(SRCS "main.c"
			    "ice.c"
			    "spiffs.c"
			    "wifi.c"
			    "socket.c"
			    "adc_c3.c"
			    "sercmd.c"
			    "uart2.c"
			    "web.c"
		    INCLUDE_DIRS ""
		    REQUIRES esp_http_server json spiffs nvs_flash esp_adc_cal esp_wifi esp_netif mdns mbedtls)
# Create a SPIFFS image from the contents of the 'spiffs_image' directory
spiffs_create_partition_image(storage ../spiffs FLASH_IN_PROJECT)
