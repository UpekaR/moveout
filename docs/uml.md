# UML class diagram (C++ engine)

The diagram matches the classes in `engine/include/moveout/` (checked by `tests/test_docs.py`: every class named
here exists in the code). Plain data structs (`Request`, `RawEvidence`, `UserState`, `Summary`, `MethodInfo`,
`FactorResult`, `RiskResult`, `Context`, `AssessedAccount`, `AnalysisResult`, `Service`) are left out of the
relationships to keep the picture readable; `AnalysisResult` and `AssessedAccount` are shown because the reports
consume them.

```mermaid
classDiagram
    direction LR

    class Engine {
        -ServiceCatalog catalog_
        -RiskConfig config_
        -RiskEngine riskEngine_
        +analyze(Request) AnalysisResult
        +run(json) json
    }
    class EngineSession {
        +setAccountCount(int)
        +~EngineSession()
    }
    class RequestParser {
        +parse(json)$ Request
    }
    class ServiceCatalog {
        +match(sender) Service*
        +match(sender, text) Service*
        +byDomain(domain) Service*
        +byId(id) Service*
        +isPersonalDomain(domain) bool
    }
    class Discovery {
        +discover(evidence) DiscoveryResult
    }
    class Account {
        -status_
        -evidence_
        +addEvidence(unique_ptr~Evidence~)
        +setStatus(status)
        +confidence()
    }
    class Evidence {
        <<abstract>>
        +strengthHundredths()* int
        +describe()* string
        +impliesRecoveryDependency()* bool
    }
    class EmailEvidence
    class SmsEvidence
    class BreachEvidence
    class UserConfirmation

    class Identifier {
        <<abstract>>
        +type()* string
        +noun()* string
        +reassignmentNote()* string
        +create(type)$ unique_ptr~Identifier~
    }
    class EmailIdentifier
    class PhoneIdentifier

    class RiskConfig {
        -weights_
        +weight(name) int
        +levelFor(score) string
    }
    class RiskEngine {
        -factors_ : vector~unique_ptr~RiskFactor~~
        +assess(Account, Context) RiskResult
    }
    class RiskFactor {
        <<abstract>>
        +evaluate(Account, Context)* FactorResult
        +name()* string
    }
    class SensitivityFactor
    class RecoveryDependencyFactor
    class FinancialImpactFactor
    class BreachExposureFactor
    class RecencyFactor
    class UncertaintyFactor

    class MigrationPlanner {
        +prioritise(accounts)
        +daysRemaining(Date, Date) int
        +daysRemaining(string, string) int
    }
    class ProgressAnalyzer {
        +summarize(accounts) Summary
    }
    class RecommendationEngine {
        +forAccount(Account, RiskResult) string
        +nextAction(accounts) string
        +howToChange(name, Service*, bool&) string
    }
    class Date {
        +daysUntil(Date) int
        +operator<(Date) bool
    }

    class ReportGenerator {
        <<abstract>>
        +generate(AnalysisResult)* string
        +format()* string
        +fileExtension()* string
        +mimeType()* string
    }
    class JsonReport
    class MarkdownReport
    class HtmlReport
    class ReportFactory {
        +create(format)$ unique_ptr~ReportGenerator~
        +formats()$ vector~string~
    }
    class AnalysisResult
    class AssessedAccount

    class EngineError
    class ValidationError
    class ConfigError

    Evidence <|-- EmailEvidence
    Evidence <|-- SmsEvidence
    Evidence <|-- BreachEvidence
    Evidence <|-- UserConfirmation
    Identifier <|-- EmailIdentifier
    Identifier <|-- PhoneIdentifier
    RiskFactor <|-- SensitivityFactor
    RiskFactor <|-- RecoveryDependencyFactor
    RiskFactor <|-- FinancialImpactFactor
    RiskFactor <|-- BreachExposureFactor
    RiskFactor <|-- RecencyFactor
    RiskFactor <|-- UncertaintyFactor
    ReportGenerator <|-- JsonReport
    ReportGenerator <|-- MarkdownReport
    ReportGenerator <|-- HtmlReport
    EngineError <|-- ValidationError
    EngineError <|-- ConfigError

    Engine *-- ServiceCatalog
    Engine *-- RiskConfig
    Engine *-- RiskEngine
    RiskEngine *-- RiskFactor : owns 6
    RiskFactor --> RiskConfig : reads values
    Account *-- Evidence : owns
    Discovery --> ServiceCatalog : matches senders
    Discovery ..> Account : creates
    Engine ..> RequestParser : validates with
    Engine ..> Discovery : uses
    Engine ..> MigrationPlanner : uses
    Engine ..> ProgressAnalyzer : uses
    Engine ..> RecommendationEngine : uses
    Engine ..> Identifier : creates
    RecommendationEngine --> Identifier : wording by type
    AnalysisResult *-- AssessedAccount
    AssessedAccount *-- Account
    ReportFactory ..> ReportGenerator : creates
    JsonReport ..> ReportFactory : embeds markdown/html
    ReportGenerator ..> AnalysisResult : reads
    EngineSession ..> Engine : times one run
    MigrationPlanner ..> Date : uses
```

`EngineError` derives from `std::runtime_error` (not drawn). Ownership is always `std::unique_ptr`; there is no raw
`new`/`delete`. See [oop-mapping.md](oop-mapping.md) for the concept-by-concept references with line numbers.
