 
#include <crow.h>
#include <crow/middlewares/cors.h>
#include <pqxx/pqxx>
#include <aws/core/Aws.h>
#include <aws/s3/S3Client.h>
#include <aws/s3/model/PutObjectRequest.h>
#include <aws/core/auth/AWSCredentialsProvider.h>
#include <aws/core/utils/UUID.h>
#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <ctime>
#include <iomanip>
#include <map>

 

 
std::string db_connection_string = "host=curecloud-db22111.chwao00oapph.eu-north-1.rds.amazonaws.com dbname=postgres user=postgres password=n221117n";

 
const Aws::String aws_access_key_id = "AKIAYZVWJCYMJPKBN5ET";
const Aws::String aws_secret_access_key = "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";
const Aws::String s3_bucket_name = "cure-cloud22111";
const Aws::String aws_region = "eu-north-1";

 
const int SERVER_PORT = 18080;

 

 
void initializeDatabase() {
    try {
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        
        txn.exec(R"(
            CREATE TABLE IF NOT EXISTS patients (
                id SERIAL PRIMARY KEY,
                name VARCHAR(255) NOT NULL,
                dob DATE NOT NULL,
                condition VARCHAR(255) NOT NULL,
                image_url VARCHAR(500),
                created_at TIMESTAMP DEFAULT CURRENT_TIMESTAMP
            )
        )");
        
        txn.commit();
        std::cout << "Database initialized successfully!" << std::endl;
    } catch (const std::exception& e) {
        std::cerr << "Database initialization error: " << e.what() << std::endl;
        exit(1);
    }
}

 
std::string uploadToS3(const std::string& fileContent, const std::string& fileName) {
    try {
        
        Aws::SDKOptions options;
        Aws::InitAPI(options);
        
        
        auto credentials = Aws::MakeShared<Aws::Auth::SimpleAWSCredentialsProvider>(
            "SimpleAWSCredentialsProvider",
            aws_access_key_id,
            aws_secret_access_key
        );
        
        
        Aws::S3::S3ClientConfiguration clientConfig;
        clientConfig.region = aws_region;
        Aws::S3::S3Client s3_client(clientConfig);
        
        
        Aws::Utils::UUID uuid = Aws::Utils::UUID::RandomUUID();
        std::string uniqueFileName = "patient-images/" + std::string(uuid) + "_" + fileName;
        
        
        Aws::S3::Model::PutObjectRequest putObjectRequest;
        putObjectRequest.SetBucket(s3_bucket_name);
        putObjectRequest.SetKey(uniqueFileName);
        
        
        auto requestStream = Aws::MakeShared<Aws::StringStream>("PutObjectInputStream");
        *requestStream << fileContent;
        putObjectRequest.SetBody(requestStream);
        
        
        putObjectRequest.SetContentType("application/octet-stream");
        
        
        auto putObjectOutcome = s3_client.PutObject(putObjectRequest);
        
        if (putObjectOutcome.IsSuccess()) {
            std::string s3_url = "https://" + s3_bucket_name + ".s3." + aws_region + ".amazonaws.com/" + uniqueFileName;
            std::cout << "File uploaded successfully: " << s3_url << std::endl;
            
            Aws::ShutdownAPI(options);
            return s3_url;
        } else {
            std::cerr << "S3 upload failed: " << putObjectOutcome.GetError().GetMessage() << std::endl;
            Aws::ShutdownAPI(options);
            return "";
        }
    } catch (const std::exception& e) {
        std::cerr << "S3 upload error: " << e.what() << std::endl;
        return "";
    }
}

/**
 * Convert patient data to JSON string
 */
std::string patientToJson(int id, const std::string& name, const std::string& dob, 
                         const std::string& condition, const std::string& imageUrl) {
    std::ostringstream json;
    json << "{"
         << "\"id\":" << id << ","
         << "\"name\":\"" << name << "\","
         << "\"dob\":\"" << dob << "\","
         << "\"condition\":\"" << condition << "\","
         << "\"image_url\":\"" << (imageUrl.empty() ? "" : imageUrl) << "\""
         << "}";
    return json.str();
}

 

 
crow::response getPatients() {
    try {
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        auto result = txn.exec("SELECT id, name, dob, condition, image_url FROM patients ORDER BY created_at DESC");
        
        std::ostringstream json;
        json << "[";
        bool first = true;
        
        for (auto row : result) {
            if (!first) json << ",";
            json << patientToJson(
                row[0].as<int>(),
                row[1].as<std::string>(),
                row[2].as<std::string>(),
                row[3].as<std::string>(),
                row[4].is_null() ? "" : row[4].as<std::string>()
            );
            first = false;
        }
        
        json << "]";
        txn.commit();
        
        auto response = crow::response(200, json.str());
        response.add_header("Content-Type", "application/json");
        return response;
        
    } catch (const std::exception& e) {
        std::cerr << "Error fetching patients: " << e.what() << std::endl;
        auto response = crow::response(500, "{\"error\":\"Database error\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    }
}

/**
 * POST /api/patients - Create a new patient record
 */
crow::response createPatient(const crow::request& req) {
    try {
        
        auto body = crow::json::load(req.body);
        
        if (!body || !body.has("name") || !body.has("dob") || !body.has("condition")) {
            auto response = crow::response(400, "{\"error\":\"Missing required fields\"}");
            response.add_header("Content-Type", "application/json");
            return response;
        }
        
        std::string name = body["name"].s();
        std::string dob = body["dob"].s();
        std::string condition = body["condition"].s();
        
        
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        
        auto result = txn.exec_params(
            "INSERT INTO patients (name, dob, condition) VALUES ($1, $2, $3) RETURNING id",
            name, dob, condition
        );
        
        int patientId = result[0][0].as<int>();
        txn.commit();
        
        
        std::string patientJson = patientToJson(patientId, name, dob, condition, "");
        
        auto response = crow::response(201, patientJson);
        response.add_header("Content-Type", "application/json");
        return response;
        
    } catch (const std::exception& e) {
        std::cerr << "Error creating patient: " << e.what() << std::endl;
        auto response = crow::response(500, "{\"error\":\"Database error\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    }
}

 
crow::response uploadPatientFile(const crow::request& req, int patientId) {
    try {
        
        auto formData = req.body;
        
        
        size_t filenameStart = formData.find("filename=\"");
        if (filenameStart == std::string::npos) {
            auto response = crow::response(400, "{\"error\":\"No file provided\"}");
            response.add_header("Content-Type", "application/json");
            return response;
        }
        
        filenameStart += 10;
        size_t filenameEnd = formData.find("\"", filenameStart);
        std::string fileName = formData.substr(filenameStart, filenameEnd - filenameStart);
        
        
        size_t contentStart = formData.find("\r\n\r\n");
        if (contentStart == std::string::npos) {
            auto response = crow::response(400, "{\"error\":\"Invalid file format\"}");
            response.add_header("Content-Type", "application/json");
            return response;
        }
        
        contentStart += 4;
        size_t contentEnd = formData.rfind("\r\n--");
        std::string fileContent = formData.substr(contentStart, contentEnd - contentStart);
        
        
        std::string s3Url = uploadToS3(fileContent, fileName);
        
        if (s3Url.empty()) {
            auto response = crow::response(500, "{\"error\":\"File upload failed\"}");
            response.add_header("Content-Type", "application/json");
            return response;
        }
        
        
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        
        txn.exec_params("UPDATE patients SET image_url = $1 WHERE id = $2", s3Url, patientId);
        txn.commit();
        
        auto response = crow::response(200, "{\"message\":\"File uploaded successfully\",\"url\":\"" + s3Url + "\"}");
        response.add_header("Content-Type", "application/json");
        return response;
        
    } catch (const std::exception& e) {
        std::cerr << "Error uploading file: " << e.what() << std::endl;
        auto response = crow::response(500, "{\"error\":\"Upload failed\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    }
}

 

 
int calculateAge(const std::string& dob) {
    
    std::tm tm = {};
    std::istringstream ss(dob);
    ss >> std::get_time(&tm, "%Y-%m-%d");
    
    auto now = std::time(nullptr);
    auto birth = std::mktime(&tm);
    auto age = (now - birth) / (365.25 * 24 * 3600);
    return static_cast<int>(age);
}

 
std::string getAgeGroup(int age) {
    if (age < 18) return "0-17";
    if (age < 30) return "18-29";
    if (age < 45) return "30-44";
    if (age < 60) return "45-59";
    return "60+";
}

 
crow::response getResearchAnalytics(const crow::request& req) {
    try {
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        // Parse query parameters for filtering (handle missing params safely)
        const char* dateFromParam = req.url_params.get("dateFrom");
        const char* dateToParam = req.url_params.get("dateTo");
        const char* conditionParam = req.url_params.get("condition");

        std::string dateFrom = dateFromParam ? std::string(dateFromParam) : std::string();
        std::string dateTo = dateToParam ? std::string(dateToParam) : std::string();
        std::string conditionFilter = conditionParam ? std::string(conditionParam) : std::string();
        
        
        std::string sql = "SELECT name, dob, condition, created_at FROM patients WHERE 1=1";
        
        if (!dateFrom.empty()) {
            sql += " AND created_at >= '" + dateFrom + "'";
        }
        if (!dateTo.empty()) {
            sql += " AND created_at <= '" + dateTo + " 23:59:59'";
        }
        if (!conditionFilter.empty()) {
            sql += " AND condition = '" + conditionFilter + "'";
        }
        
        sql += " ORDER BY created_at DESC";
        
        
        auto result = txn.exec(sql);
        
        
        std::map<std::string, int> conditions;
        std::map<std::string, int> ageGroups;
        std::map<std::string, int> trends;
        int totalPatients = 0;
        int totalAge = 0;
        std::string topCondition = "";
        int maxConditionCount = 0;
        int recentPatients = 0;
        
        
        auto now = std::time(nullptr);
        auto thirtyDaysAgo = now - (30 * 24 * 3600);
        
        for (auto row : result) {
            totalPatients++;
            
            std::string condition = row[2].as<std::string>();
            std::string dob = row[1].as<std::string>();
            std::string createdAt = row[3].as<std::string>();
            
            
            conditions[condition]++;
            if (conditions[condition] > maxConditionCount) {
                maxConditionCount = conditions[condition];
                topCondition = condition;
            }
            
            
            int age = calculateAge(dob);
            totalAge += age;
            std::string ageGroup = getAgeGroup(age);
            ageGroups[ageGroup]++;
            
            
            std::string month = createdAt.substr(0, 7); // YYYY-MM
            trends[month]++;
            
            
            std::tm tm = {};
            std::istringstream ss(createdAt);
            ss >> std::get_time(&tm, "%Y-%m-%d %H:%M:%S");
            auto createdTime = std::mktime(&tm);
            if (createdTime > thirtyDaysAgo) {
                recentPatients++;
            }
        }
        
        txn.commit();
        
        
        double averageAge = totalPatients > 0 ? static_cast<double>(totalAge) / totalPatients : 0.0;
        
        
        std::ostringstream json;
        json << "{"
             << "\"conditions\":{";
        
        bool first = true;
        for (auto& pair : conditions) {
            if (!first) json << ",";
            json << "\"" << pair.first << "\":" << pair.second;
            first = false;
        }
        
        json << "},\"ageGroups\":{";
        first = true;
        for (auto& pair : ageGroups) {
            if (!first) json << ",";
            json << "\"" << pair.first << "\":" << pair.second;
            first = false;
        }
        
        json << "},\"trends\":{";
        first = true;
        for (auto& pair : trends) {
            if (!first) json << ",";
            json << "\"" << pair.first << "\":" << pair.second;
            first = false;
        }
        
        json << "},\"summary\":{"
             << "\"totalPatients\":" << totalPatients << ","
             << "\"averageAge\":" << averageAge << ","
             << "\"topCondition\":\"" << topCondition << "\","
             << "\"recentPatients\":" << recentPatients
             << "}}";
        
        auto response = crow::response(200, json.str());
        response.add_header("Content-Type", "application/json");
        return response;
        
    } catch (const std::exception& e) {
        std::cerr << "Error fetching research analytics: " << e.what() << std::endl;
        auto response = crow::response(500, "{\"error\":\"Database error\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    }
}

 
crow::response exportResearchData() {
    try {
        pqxx::connection conn(db_connection_string);
        pqxx::work txn(conn);
        
        auto result = txn.exec("SELECT name, dob, condition, created_at FROM patients ORDER BY created_at DESC");
        
        std::ostringstream csv;
        csv << "Patient_ID,Age_Group,Condition,Registration_Date\n";
        
        int patientId = 1;
        for (auto row : result) {
            std::string name = row[0].as<std::string>();
            std::string dob = row[1].as<std::string>();
            std::string condition = row[2].as<std::string>();
            std::string createdAt = row[3].as<std::string>();
            
        
            int age = calculateAge(dob);
            std::string ageGroup = getAgeGroup(age);
            
            csv << "Patient_" << std::setfill('0') << std::setw(3) << patientId << ","
                << ageGroup << ","
                << condition << ","
                << createdAt.substr(0, 10) << "\n";
            
            patientId++;
        }
        
        txn.commit();
        
        auto response = crow::response(200, csv.str());
        response.add_header("Content-Type", "text/csv");
        response.add_header("Content-Disposition", "attachment; filename=curecloud-research-data.csv");
        return response;
        
    } catch (const std::exception& e) {
        std::cerr << "Error exporting research data: " << e.what() << std::endl;
        auto response = crow::response(500, "{\"error\":\"Export failed\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    }
}

 

int main() {
    std::cout << "Starting CureCloud Backend Server..." << std::endl;
    
    
    initializeDatabase();
    
    
    pqxx::connection conn(db_connection_string);
    pqxx::work txn(conn);
    conn.prepare("INSERT INTO patients (name, dob, condition) VALUES ($1, $2, $3) RETURNING id");
    conn.prepare("UPDATE patients SET image_url = $1 WHERE id = $2");
    txn.commit();
    
    
    crow::App<crow::CORSHandler> app;
    app.loglevel(crow::LogLevel::Info);

    
    auto& cors = app.get_middleware<crow::CORSHandler>();
    cors
        .global()
        .origin("*")  // Allow requests from any origin, or use "http://127.0.0.1:5500" for specific origin
        .methods("GET"_method, "POST"_method, "OPTIONS"_method)
        .headers("Content-Type", "Authorization", "X-Requested-With");

    
    CROW_ROUTE(app, "/api/patients").methods("GET"_method)(getPatients);
    
    CROW_ROUTE(app, "/api/patients").methods("POST"_method)(createPatient);
    
    CROW_ROUTE(app, "/api/patients/<int>/upload").methods("POST"_method)(uploadPatientFile);
    
    
    CROW_ROUTE(app, "/api/research/analytics").methods("GET"_method)(getResearchAnalytics);
    
    CROW_ROUTE(app, "/api/research/export").methods("GET"_method)(exportResearchData);
    
    
    CROW_ROUTE(app, "/health")([](){
        auto response = crow::response(200, "{\"status\":\"healthy\"}");
        response.add_header("Content-Type", "application/json");
        return response;
    });
    
    
    std::cout << "Server starting on port " << SERVER_PORT << std::endl;
    app.port(SERVER_PORT).multithreaded().run();
    
    return 0;
}
