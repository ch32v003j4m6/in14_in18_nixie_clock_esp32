// Сертификат УЦ сервиса управления (server/setup-cert.sh). Часы доверяют только серверу с сертификатом,
// подписанным этим УЦ. Сертификат открытый; закрытый ключ УЦ хранится только у владельца сервиса.
#pragma once
static const char CLOUD_CA_PEM[] = R"PEM(
-----BEGIN CERTIFICATE-----
MIIBdjCCARygAwIBAgIUVWWYHwFplbMJ4ZIHgoHi0W2tA3wwCgYIKoZIzj0EAwIw
ITEfMB0GA1UEAwwWTml4aWUgQ2xvY2sgU2VydmljZSBDQTAeFw0yNjEyMTkxOTA4
MThaFw00NjEyMTQxOTA4MThaMCExHzAdBgNVBAMMFk5peGllIENsb2NrIFNlcnZp
Y2UgQ0EwWTATBgcqhkjOPQIBBggqhkjOPQMBBwNCAARtW02fiJQsbygYaelH6QNe
aPtqO0MBBEY/GaSjoV98X6CXodf9rQGeflLIpQRQv8H8RBrsYGH5fCFtJ9N8RoCO
ozIwMDAdBgNVHQ4EFgQUolUe04Y3hBdTDPhtZv1YZ+XFn3cwDwYDVR0TAQH/BAUw
AwEB/zAKBggqhkjOPQQDAgNIADBFAiB9riIApz7t2EMHh0TiaAUQSLNxeXRjMQXQ
fJlqYUsYlQIhALGDgojWXcm8sjlrKShGNQPxYwWSn4iaNhj+aylrpgd2
-----END CERTIFICATE-----
)PEM";
