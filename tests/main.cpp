int controllerTests();int transportTests();int hardwareTests();
int main(){return controllerTests()||transportTests()||hardwareTests();}
