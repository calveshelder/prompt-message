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

	// Array of book codes to choose from
	const char *books[] = {"MAT", "MRK", "LUK", "JHN", "ROM", "EPH", "PHP", "COL", "1TH", "JAS", "1PE", "1JN"};
	int num_books = sizeof(books) / sizeof(books[0]);

	// Pick a book based on the day
	srand(time(NULL) / 86400);
	int book_idx = rand() % num_books;
	const char *selected_book = books[book_idx];

	chunk.response = malloc(1); // Initialise memory.
	chunk.size = 0;

	curl_global_init(CURL_GLOBAL_DEFAULT);
	curl = curl_easy_init();

	if (curl) {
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
			
			// FIRST API CALL: Get the book's chapter list
			char url[256];
			snprintf(url, sizeof(url), "https://bible-api.com/data/web/%s", selected_book);
			printf("Fetching book chapters from: %s\n", url);
			
			curl_easy_setopt(curl, CURLOPT_URL, url);
			curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
			curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, ResponseCallback);
			curl_easy_setopt(curl, CURLOPT_WRITEDATA, (void *)&chunk);

			res = curl_easy_perform(curl);
			if (res != CURLE_OK) {
				fprintf(stderr, "curl_easy_perform() failed: %s\n", curl_easy_strerror(res));
				fclose(f);
				curl_easy_cleanup(curl);
				free(chunk.response);
				curl_global_cleanup();
				return 0;
			}

			// Parse the chapter list
			cJSON *json = cJSON_Parse(chunk.response);
			cJSON *chapters = cJSON_GetObjectItemCaseSensitive(json, "chapters");
			
			char *chapter_url = NULL;
			if (cJSON_IsArray(chapters)) {
				int num_chapters = cJSON_GetArraySize(chapters);
				int chapter_idx = rand() % num_chapters;
				cJSON *chapter = cJSON_GetArrayItem(chapters, chapter_idx);
				cJSON *url_obj = cJSON_GetObjectItemCaseSensitive(chapter, "url");
				
				if (cJSON_IsString(url_obj) && url_obj->valuestring != NULL) {
					chapter_url = strdup(url_obj->valuestring);
					printf("Selected chapter URL: %s\n", chapter_url);
				}
			}
			cJSON_Delete(json);

			if (chapter_url == NULL) {
				fprintf(stderr, "Failed to get chapter URL\n");
				fclose(f);
				curl_easy_cleanup(curl);
				free(chunk.response);
				curl_global_cleanup();
				return 0;
			}

			// SECOND API CALL: Get the actual verses
			// Reset the memory chunk for the second request
			free(chunk.response);
			chunk.response = malloc(1);
			chunk.size = 0;

			curl_easy_setopt(curl, CURLOPT_URL, chapter_url);
			res = curl_easy_perform(curl);
			
			if (res != CURLE_OK) {
				fprintf(stderr, "curl_easy_perform() failed: %s\n", curl_easy_strerror(res));
			} else {
				// Parse and write verses
				cJSON *json2 = cJSON_Parse(chunk.response);
				cJSON *verses = cJSON_GetObjectItemCaseSensitive(json2, "verses");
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
							}
							fprintf(f, "%s\n", copy);
							free(copy);
						}
					}
				}
				cJSON_Delete(json2);
			}

			free(chapter_url);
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

