#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <string.h>
#include <unistd.h>
#include <cjson/cJSON.h>

// Struct to hold response data from bible-api.com.
struct Memory {
	char *response;
	size_t size;
};

// Callback function to handle the data received from the API.
static size_t ResponseCallback(void *contents, size_t size, size_t nmemb, void *userp) {
	size_t totalSize = size * nmemb;
	struct Memory *mem = (struct Memory *)userp;

	char *ptr = realloc(mem->response, mem->size + totalSize + 1);
	if (ptr == NULL) {
		printf("Not enough memory to allocate buffer.\n");
		return 0;
	}

	mem->response = ptr;
	memcpy(&(mem->response[mem->size]), contents, totalSize);
	mem->size += totalSize;
	mem->response[mem->size] = '\0';

	return totalSize;
}

int main(int argc, char **argv) {
	CURL *curl;
	CURLcode res;
	struct Memory chunk;

	chunk.response = malloc(1); // Initialise memory.
	chunk.size = 0;

	curl_global_init(CURL_GLOBAL_DEFAULT);
	curl = curl_easy_init();

	if (curl) {
		// Set the URL of the API endpoint.
		char url[256];
		snprintf(url, sizeof(url), "https://bible-api.com/data/web/JHN/1");

		// Initialising libcurl.
		
		// Setting the URL.
		curl_easy_setopt(curl, CURLOPT_URL, url);

		// Follow redirect
		curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);

		// Set the callback function to handle the response data.
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, ResponseCallback);

		// Pass the memory struct to the callback function.
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);

		// Perform the HTTP GET request.
		const char *path = (argc >= 2) ? argv[1] : getenv("PROMPT_MESSAGES");
		if (path == NULL) {
			printf("Err");
			return 0;
		}
		FILE *f = fopen(path, "a+");
		if (f == NULL) return 0;
		fseek(f, 0, SEEK_END);
		size_t size = ftell(f);
		if (size == 0) {
			printf("Fetching from API\n");
			res = curl_easy_perform(curl);
			// Check for errors.
			if (res != CURLE_OK) {
				fprintf(stderr, "curl_easy_perform() failed: %s\n", curl_easy_strerror(res));
			} 			
			cJSON *json = cJSON_Parse(chunk.response);
			cJSON *verses = cJSON_GetObjectItemCaseSensitive(json, "verses");
			cJSON *verse = NULL;
			if (cJSON_IsArray(verses)) {
				cJSON_ArrayForEach(verse, verses) {
					cJSON *text = cJSON_GetObjectItemCaseSensitive(verse, "text");
					if (cJSON_IsString(text) && text->valuestring != NULL) {
						char *copy = strdup(text->valuestring);
						for (int i = 0; i < strlen(copy); ++i) {
							if (copy[i] == '\n') {
								copy[i] = ' ';
							}
							printf("%c", copy[i]);
						}
						fprintf(f, "%s\n", copy);
						free(copy);
					}
				}
			}

			cJSON_Delete(json);
		}

		// Cleanup.
		fclose(f);
		curl_easy_cleanup(curl);
	}

	// Free allocated memory.
	free(chunk.response);

	curl_global_cleanup();

	const char *path = (argc >= 2) ? argv[1] : getenv("PROMPT_MESSAGES");
	if (!path) return 0;
	FILE *f = fopen(path, "r"); if (!f) return 0;

	// Reservoir sample one line
	char *line = NULL; size_t len = 0; ssize_t r;
	char *chosen = NULL; size_t n = 0;
	srand((unsigned)time(NULL) ^ getpid());
	while ((r = getline(&line, &len, f)) != -1) {
		if (rand() % ++n == 0) { free(chosen); chosen = strndup(line, r); }
	}
	fclose(f); free(line);
	if (chosen) {
		// Faint color, then reset.
		printf("\033[2m%s\033[0m\n", chosen);
		free(chosen);
	}
	return 0;
}

